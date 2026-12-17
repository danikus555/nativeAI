# Local multi-stage build; no hosted CI. Explicit docker compose build consents to downloads.
FROM debian:bookworm-slim AS build
RUN apt-get update && apt-get install -y --no-install-recommends build-essential cmake git ca-certificates zlib1g-dev python3 && rm -rf /var/lib/apt/lists/*
WORKDIR /src
COPY CMakeLists.txt ./
COPY include include
COPY src src
COPY tests tests
COPY docker/server.py docker/server.py
RUN cmake -S . -B /build -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON \
 && cmake --build /build --parallel 2 && ctest --test-dir /build --output-on-failure \
 && python3 tests/docker_api_test.py
RUN git clone --depth 1 --branch b5046 https://github.com/ggml-org/llama.cpp.git /engine \
 && case "$(git -C /engine rev-parse HEAD)" in 74d4f5b*) ;; *) exit 1 ;; esac \
 && cmake -S /engine -B /engine/build -DCMAKE_BUILD_TYPE=Release -DGGML_NATIVE=OFF -DGGML_METAL=OFF -DGGML_CUDA=OFF -DGGML_VULKAN=OFF -DLLAMA_CURL=OFF -DBUILD_SHARED_LIBS=OFF -DLLAMA_BUILD_TESTS=OFF -DLLAMA_BUILD_SERVER=OFF \
 && cmake --build /engine/build --target llama-cli --parallel 2 \
 && /engine/build/bin/llama-cli --version
FROM debian:bookworm-slim AS runtime
RUN apt-get update && apt-get install -y --no-install-recommends python3 libstdc++6 libgcc-s1 libgomp1 zlib1g && rm -rf /var/lib/apt/lists/* \
 && mkdir -p /workspace/IN/MODELS /opt/nativeai /run/nativeai \
 && chown -R 10001:10001 /workspace /run/nativeai
COPY --from=build /build/nativeai /usr/local/bin/nativeai
COPY --from=build /engine/build/bin/llama-cli /usr/local/bin/llama-cli
COPY --from=build /engine/LICENSE /opt/nativeai/llama-license
COPY ui/index.html /opt/nativeai/index.html
COPY docker/server.py docker/web-bridge.js /opt/nativeai/
ENV NATIVEAI_ENGINE=/usr/local/bin/llama-cli PYTHONDONTWRITEBYTECODE=1
USER 10001:10001
WORKDIR /workspace
EXPOSE 8765
ENTRYPOINT ["python3","/opt/nativeai/server.py"]
