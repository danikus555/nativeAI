"use strict";
// Browser transport for the existing native UI. No external dependencies.
(() => {
  let catalogue = new Map(), active = null, polling = false, sample = false;
  // The native service describes itself through /v1/health; the Docker transport does not.
  let service = {models_label:"Docker · models/ (read-only host folder)",
    models_hint:"Copy trusted GGUF files into the repository models/ folder, then Refresh models.",
    gpu_info:"Docker CPU backend · native GPU telemetry is not available here."};
  const receive = data => window.nativeReceive(data);
  const api = async (path, method = "GET", data) => {
    const options = {method, credentials: "same-origin", cache: "no-store"};
    if (data !== undefined) {
      options.headers = {"Content-Type": "application/json"};
      options.body = JSON.stringify(data);
    }
    const response = await fetch("/v1/" + path, options);
    const value = await response.json();
    if (!response.ok) throw new Error(value.message || "Request failed");
    return value;
  };
  async function scan() {
    const items = await api("models");
    catalogue = new Map(items.map(item => [item.name, item.id]));
    receive({type:"models", workspace:service.models_label, items:[...catalogue.keys()]});
  }
  async function watch(id) {
    if (polling) return;
    polling = true;
    let lastText = "", lastLog = "";
    try {
      while (active === id) {
        const job = await api("jobs/" + id);
        // Stream snapshots are bounded by server. Full text replaces on terminal event.
        if (job.text.startsWith(lastText) && job.text.length > lastText.length)
          receive({type:"stream", channel:"answer", text:job.text.slice(lastText.length)});
        if (job.log.startsWith(lastLog) && job.log.length > lastLog.length)
          receive({type:"stream", channel:"log", text:job.log.slice(lastLog.length)});
        lastText = job.text; lastLog = job.log;
        if (job.state !== "running") {
          receive({type:"result", action:"run", ...job});
          if (job.reason && !job.stopped) document.getElementById("message").textContent = "Inference " + job.reason;
          active = null;
          break;
        }
        await new Promise(resolve => setTimeout(resolve, 750));
      }
    } catch (error) {
      active = null;
      receive({type:"error", text:error.message});
    } finally { polling = false; }
  }
  window.nativeAIWebPost = async (action, data = {}) => {
    try {
      if (action === "start") {
        receive({type:"busy", action});
        const health = await api("health");
        if (health.transport === "native") service = {models_label:health.models_label, models_hint:health.models_hint, gpu_info:null};
        const result = await api("status");
        receive({type:"result", action, ...result});
        // The native service reports its GPU engine in the status text, which the UI already shows.
        if (service.gpu_info) document.getElementById("gpuInfo").textContent = service.gpu_info;
        await scan();
      } else if (action === "models") {
        await scan();
      } else if (action === "telemetry") {
        if (sample) return;
        sample = true;
        try {
          const result = await api("telemetry");
          if (result.exit !== 0) throw new Error("Telemetry unavailable");
          receive({type:"telemetry", text:result.text});
        } catch { receive({type:"telemetry-error"}); }
        finally { sample = false; }
      } else if (action === "inspect" || action === "run") {
        receive({type:"busy", action});
        const request = {model_id:catalogue.get(data.model), context:data.context};
        if (data.gpuLayers) request.gpu_layers = data.gpuLayers;
        if (action === "inspect") {
          receive({type:"result", action, ...await api("inspect", "POST", request)});
        } else {
          request.prompt = data.prompt;
          request.max_output_tokens = data.tokens;
          if (data.threads) request.threads = data.threads;
          if (data.seed !== null) request.seed = data.seed;
          const job = await api("inferences", "POST", request);
          active = job.job_id;
          void watch(active);
        }
      } else if (action === "stop") {
        if (active) await api("jobs/" + active, "DELETE");
      } else if (action === "set-reserve") {
        receive({type:"busy", action});
        receive({type:"result", action, ...await api("reserve", "POST", {percent:data.percent})});
      } else if (action === "choose") {
        receive({type:"saved", text:service.models_hint});
      } else if (action === "save") {
        const url = URL.createObjectURL(new Blob([data.text], {type:"text/plain"}));
        const link = document.createElement("a");
        link.href = url; link.download = data.kind === "log" ? "nativeai-log.txt" : "nativeai-answer.txt";
        link.click(); setTimeout(() => URL.revokeObjectURL(url), 1000);
        receive({type:"saved", text:"Download requested."});
      }
    } catch (error) { receive({type:"error", text:error.message}); }
  };
})();
