#import <Cocoa/Cocoa.h>
#import <WebKit/WebKit.h>
#include "nativeai/utf8_stream.hpp"
#include "nativeai/answer_filter.hpp"
#include "nativeai/logger.hpp"
static NSString *clean(const std::string& value) {
    return [[NSString alloc] initWithBytes:value.data() length:value.size() encoding:NSUTF8StringEncoding] ?: @"";
}
static BOOL validNumber(id value,NSInteger min,NSInteger max) {
    if(![value isKindOfClass:NSNumber.class])return NO;
    double d=[value doubleValue];NSInteger i=[value integerValue];
    return d==static_cast<double>(i)&&i>=min&&i<=max;
}
@interface NativeWindow : NSObject <NSApplicationDelegate, WKScriptMessageHandler, WKNavigationDelegate>
@property(nonatomic,strong) NSWindow *window;
@property(nonatomic,strong) WKWebView *web;
@property(nonatomic,strong) NSString *cli;
@property(nonatomic,strong) NSString *html;
@property(nonatomic,strong) NSString *workspace;
@property(nonatomic,strong) NSTask *task;
@property(nonatomic,strong) NSTask *probe;
@property(nonatomic,strong) NSString *taskAction;
@property(nonatomic) BOOL stopped;
@property(nonatomic,strong) NSString *session;
@end
@implementation NativeWindow
- (void)send:(NSDictionary *)data {
    NSData *encoded=[NSJSONSerialization dataWithJSONObject:data options:0 error:nullptr];
    if(!encoded)return;
    NSString *json=[[NSString alloc] initWithData:encoded encoding:NSUTF8StringEncoding];
    [self.web evaluateJavaScript:[NSString stringWithFormat:@"window.nativeReceive(%@)",json] completionHandler:nil];
}
- (void)models {
    NSString *dir=[self.workspace stringByAppendingPathComponent:@"IN/MODELS"];
    NSArray *all=[[NSFileManager defaultManager] contentsOfDirectoryAtPath:dir error:nullptr];
    NSMutableArray *names=[NSMutableArray array];
    for(NSString *name in all)if([name.pathExtension isEqualToString:@"gguf"])[names addObject:name];
    [names sortUsingSelector:@selector(localizedStandardCompare:)];
    [self send:@{@"type":@"models",@"items":names,@"workspace":self.workspace}];
}
- (void)readPipe:(NSFileHandle *)reader collected:(NSMutableString *)collected streaming:(BOOL)streaming channel:(NSString *)channel {
    nativeai::Utf8Stream decoder;nativeai::AnswerFilter filter;
    BOOL filterAnswer=streaming&&[channel isEqualToString:@"answer"];NSUInteger total=0;constexpr NSUInteger cap=1048576;
    while(YES) {
        @autoreleasepool {
            NSData *part=[reader availableData];if(!part.length)break;
            if(total>=cap)continue;
            NSUInteger n=MIN(part.length,cap-total);total+=n;
            auto decoded=decoder.feed(std::string_view(static_cast<const char*>(part.bytes),n));
            NSString *chunk=clean(filterAnswer?filter.feed(decoded):decoded);
            if(chunk.length){
                [collected appendString:chunk];
                if(streaming)dispatch_async(dispatch_get_main_queue(),^{[self send:@{@"type":@"stream",@"channel":channel,@"text":chunk}];});
            }
        }
    }
    auto decoded=decoder.feed("",true);
    NSString *tail=clean(filterAnswer?filter.feed(decoded,true):decoded);
    if(total>=cap)tail=[tail stringByAppendingString:@"\n[Output capped at 1 MiB]\n"];
    if(tail.length){[collected appendString:tail];if(streaming)dispatch_async(dispatch_get_main_queue(),^{[self send:@{@"type":@"stream",@"channel":channel,@"text":tail}];});}
}
- (void)launch:(NSString *)action args:(NSArray<NSString *> *)params {
    if(self.task){[self send:@{@"type":@"error",@"text":@"A task is already running."}];return;}
    NSTask *task=[NSTask new];
    NSString *request=[[NSUUID UUID] UUIDString],*workspace=[self.workspace copy],*session=self.session;
    NSMutableDictionary *environment=[[[NSProcessInfo processInfo] environment] mutableCopy];
    environment[@"NATIVEAI_SESSION_ID"]=session;environment[@"NATIVEAI_REQUEST_ID"]=request;task.environment=environment;
    task.executableURL=[NSURL fileURLWithPath:self.cli];
    task.arguments=[params arrayByAddingObjectsFromArray:@[@"--workspace",self.workspace]];
    NSPipe *output=[NSPipe pipe],*errors=[NSPipe pipe];task.standardOutput=output;task.standardError=errors;
    task.standardInput=[NSFileHandle fileHandleWithNullDevice];
    NSError *error=nil;
    if(![task launchAndReturnError:&error]){
        nativeai::log_event(workspace.fileSystemRepresentation,nativeai::LogLevel::error,"gui","TASK_LAUNCH_FAILED",{},session.UTF8String,request.UTF8String);
        [self send:@{@"type":@"error",@"text":error.localizedDescription?:@"Cannot launch core"}];return;}
    self.task=task;self.taskAction=action;self.stopped=NO;
    BOOL streaming=[action isEqualToString:@"run"];
    [self send:@{@"type":@"busy",@"action":action}];
    NSMutableString *answer=[NSMutableString string],*log=[NSMutableString string];
    dispatch_group_t group=dispatch_group_create();
    dispatch_queue_t queue=dispatch_get_global_queue(QOS_CLASS_USER_INITIATED,0);
    dispatch_group_async(group,queue,^{[self readPipe:output.fileHandleForReading collected:answer streaming:streaming channel:@"answer"];});
    dispatch_group_async(group,queue,^{[self readPipe:errors.fileHandleForReading collected:log streaming:streaming channel:@"log"];});
    dispatch_group_async(group,queue,^{[task waitUntilExit];});
    dispatch_group_notify(group,dispatch_get_main_queue(), ^{
        BOOL stopped=self.stopped;self.task=nil;self.taskAction=nil;
        [self send:@{@"type":@"result",@"action":action,@"text":answer,@"log":log,@"exit":@(task.terminationStatus),@"stopped":@(stopped)}];
        if(streaming){
            int code=task.terminationStatus;
            NSString *diagnostics=[log copy];
            dispatch_async(dispatch_get_global_queue(QOS_CLASS_UTILITY,0), ^{
                // Extract only numerical performance metrics, never store the raw engine log.
                auto metric=[&](NSString *pattern)->std::string {
                    NSRegularExpression *regex=[NSRegularExpression regularExpressionWithPattern:pattern options:0 error:nullptr];
                    NSTextCheckingResult *match=[regex firstMatchInString:diagnostics options:0 range:NSMakeRange(0,diagnostics.length)];
                    if(!match)return "unavailable";
                    return std::string([diagnostics substringWithRange:[match rangeAtIndex:1]].UTF8String);
                };
                auto speed=metric(@"llama_perf_context_print:[ \t]+eval time[^\n]*?([0-9]+(?:[.][0-9]+)?) tokens per second");
                auto prefill=metric(@"llama_perf_context_print:[ \t]+prompt eval time[^\n]*?([0-9]+(?:[.][0-9]+)?) tokens per second");
                auto offload=metric(@"offloaded ([0-9]+)/[0-9]+ layers to GPU");
                auto ms=metric(@"llama_perf_context_print:[ \t]+total time[ \t]*=[ \t]*([0-9]+(?:[.][0-9]+)?) ms");
                bool ok=nativeai::log_event(workspace.fileSystemRepresentation,
                    (!stopped&&code!=0&&code!=2)?nativeai::LogLevel::error:nativeai::LogLevel::activity,
                    "gui",stopped?"INFERENCE_STOPPED":code==0?"INFERENCE_FINISHED":code==2?"INFERENCE_DENIED":"INFERENCE_FAILED",
                    {{"exit_code",std::to_string(code)},{"generation_tok_s",speed},{"prompt_tok_s",prefill},{"engine_total_ms",ms},{"offloaded_layers",offload}},
                    session.UTF8String,request.UTF8String);
                if(!ok)dispatch_async(dispatch_get_main_queue(),^{[self send:@{@"type":@"logging-warning"}];});
            });
        }
        if([action isEqualToString:@"start"])[self models];
    });
}
- (void)telemetry {
    // Separate bounded probe; never rediscover GPU during regular samples.
    if(self.probe || (self.task && ![self.taskAction isEqualToString:@"run"]))return;
    NSTask *task=[NSTask new];NSString *workspace=[self.workspace copy];
    NSMutableDictionary *environment=[[[NSProcessInfo processInfo] environment] mutableCopy];
    environment[@"NATIVEAI_SESSION_ID"]=self.session;environment[@"NATIVEAI_REQUEST_ID"]=[[NSUUID UUID] UUIDString];task.environment=environment;
    task.executableURL=[NSURL fileURLWithPath:self.cli];task.arguments=@[@"telemetry",@"--workspace",workspace];
    NSPipe *pipe=[NSPipe pipe];task.standardOutput=pipe;task.standardError=pipe;task.standardInput=[NSFileHandle fileHandleWithNullDevice];
    NSError *error=nil;if(![task launchAndReturnError:&error])return;
    self.probe=task;
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_UTILITY,0),^{
        NSMutableString *text=[NSMutableString string];[self readPipe:pipe.fileHandleForReading collected:text streaming:NO channel:@""];
        [task waitUntilExit];
        dispatch_async(dispatch_get_main_queue(),^{
            self.probe=nil;
            if(task.terminationStatus==0 && [self.workspace isEqualToString:workspace]) [self send:@{@"type":@"telemetry",@"text":text}];
            else if([self.workspace isEqualToString:workspace]) [self send:@{@"type":@"telemetry-error"}];
        });
    });
}
- (void)save:(NSDictionary *)data {
    NSString *kind=data[@"kind"],*text=data[@"text"];
    if(![kind isKindOfClass:NSString.class]||![text isKindOfClass:NSString.class]||[text lengthOfBytesUsingEncoding:NSUTF8StringEncoding]>4194304)return;
    BOOL isLog=[kind isEqualToString:@"log"];
    if(!isLog&&![kind isEqualToString:@"answer"])return;
    NSSavePanel *panel=[NSSavePanel savePanel];panel.allowedFileTypes=@[@"txt"];
    panel.directoryURL=[NSURL fileURLWithPath:[self.workspace stringByAppendingPathComponent:@"OUT"]];
    panel.nameFieldStringValue=isLog?@"nativeai-diagnostics.txt":@"nativeai-answer.txt";
    if([panel runModal]!=NSModalResponseOK)return;
    NSError *error=nil;
    BOOL ok=[text writeToURL:panel.URL atomically:YES encoding:NSUTF8StringEncoding error:&error];
    [self send:@{@"type":@"saved",@"text":ok?@"Saved.":(error.localizedDescription?:@"Save failed.")}];
}
- (void)userContentController:(WKUserContentController *)controller didReceiveScriptMessage:(WKScriptMessage *)message {
    (void)controller;
    if(!message.frameInfo.mainFrame||![message.body isKindOfClass:NSDictionary.class])return;
    NSDictionary *data=message.body;NSString *action=data[@"action"];
    if(![action isKindOfClass:NSString.class])return;
    if([action isEqualToString:@"stop"]){if(self.task.isRunning){self.stopped=YES;[self.task terminate];}return;}
    if([action isEqualToString:@"telemetry"]){[self telemetry];return;}
    if(self.task)return;
    if([action isEqualToString:@"save"]){[self save:data];return;}
    if([action isEqualToString:@"set-reserve"]){
        id percent=data[@"percent"];if(!validNumber(percent,10,90))return;
        [self launch:action args:@[@"set-reserve",@"--percent",[percent stringValue]]];return;
    }
    if([action isEqualToString:@"choose"]){
        NSOpenPanel *panel=[NSOpenPanel openPanel];panel.canChooseDirectories=YES;panel.canChooseFiles=NO;panel.canCreateDirectories=YES;panel.allowsMultipleSelection=NO;
        if([panel runModal]==NSModalResponseOK){self.workspace=panel.URL.path;[self launch:@"start" args:@[@"start"]];}return;
    }
    if([action isEqualToString:@"start"]){[self launch:@"start" args:@[@"start"]];return;}
    if([action isEqualToString:@"models"]){[self models];return;}
    if([action isEqualToString:@"inspect"]||[action isEqualToString:@"run"]){
        NSString *model=data[@"model"],*prompt=data[@"prompt"];
        id context=data[@"context"],tokens=data[@"tokens"],threads=data[@"threads"],layers=data[@"gpuLayers"],seed=data[@"seed"];
        if(![model isKindOfClass:NSString.class]||!model.length||!validNumber(context,256,8192)||!validNumber(layers,0,257))return;
        NSMutableArray *args=[NSMutableArray arrayWithArray:@[action,@"--model",model,@"--context",[context stringValue],@"--gpu-layers",[layers stringValue]]];
        if([action isEqualToString:@"run"]){
            if(![prompt isKindOfClass:NSString.class]||!prompt.length||[prompt lengthOfBytesUsingEncoding:NSUTF8StringEncoding]>4000||!validNumber(tokens,1,2048)||!validNumber(threads,0,1024))return;
            [args addObjectsFromArray:@[@"--prompt",prompt,@"--tokens",[tokens stringValue]]];
            if(seed && seed!=NSNull.null){if(!validNumber(seed,0,4294967294LL))return;[args addObjectsFromArray:@[@"--seed",[seed stringValue]]];}
            if([threads integerValue]) [args addObjectsFromArray:@[@"--threads",[threads stringValue]]];
        }
        [self launch:action args:args];
    }
}
- (void)webView:(WKWebView *)webView decidePolicyForNavigationAction:(WKNavigationAction *)action decisionHandler:(void (^)(WKNavigationActionPolicy))handler {
    (void)webView;NSURL *url=action.request.URL;
    handler(url.isFileURL&&[url.path isEqualToString:self.html]?WKNavigationActionPolicyAllow:WKNavigationActionPolicyCancel);
}
- (void)applicationDidFinishLaunching:(NSNotification *)note {
    (void)note;
    WKWebViewConfiguration *config=[WKWebViewConfiguration new];config.websiteDataStore=WKWebsiteDataStore.nonPersistentDataStore;
    [config.userContentController addScriptMessageHandler:self name:@"nativeai"];
    self.web=[[WKWebView alloc] initWithFrame:NSZeroRect configuration:config];self.web.navigationDelegate=self;
    self.window=[[NSWindow alloc] initWithContentRect:NSMakeRect(0,0,1120,790) styleMask:NSWindowStyleMaskTitled|NSWindowStyleMaskClosable|NSWindowStyleMaskResizable|NSWindowStyleMaskMiniaturizable backing:NSBackingStoreBuffered defer:NO];
    self.window.title=@"NativeAI";self.window.minSize=NSMakeSize(680,520);self.window.contentView=self.web;
    [self.window center];[self.window makeKeyAndOrderFront:nil];
    NSURL *url=[NSURL fileURLWithPath:self.html];[self.web loadFileURL:url allowingReadAccessToURL:url.URLByDeletingLastPathComponent];
    [NSApp activateIgnoringOtherApps:YES];
}
- (BOOL)applicationShouldTerminateAfterLastWindowClosed:(NSApplication *)sender{(void)sender;return YES;}
- (void)applicationWillTerminate:(NSNotification *)note{(void)note;if(self.task.isRunning)[self.task terminate];if(self.probe.isRunning)[self.probe terminate];[self.web.configuration.userContentController removeScriptMessageHandlerForName:@"nativeai"];}
@end
int main(int argc,char **argv){
    @autoreleasepool{
        if(argc!=4)return 1;
        NSApplication *app=[NSApplication sharedApplication];[app setActivationPolicy:NSApplicationActivationPolicyRegular];
        __attribute__((objc_precise_lifetime)) NativeWindow *delegate=[NativeWindow new];delegate.session=[[NSUUID UUID] UUIDString];delegate.cli=[NSString stringWithUTF8String:argv[1]];delegate.html=[NSString stringWithUTF8String:argv[2]];delegate.workspace=[NSString stringWithUTF8String:argv[3]];
        app.delegate=delegate;[app run];return 0;
    }
}
