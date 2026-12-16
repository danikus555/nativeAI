#import <Cocoa/Cocoa.h>
#import <WebKit/WebKit.h>
@interface NativeWindow : NSObject <NSApplicationDelegate, WKScriptMessageHandler, WKNavigationDelegate>
@property(nonatomic,strong) NSWindow *window;
@property(nonatomic,strong) WKWebView *web;
@property(nonatomic,strong) NSString *cli;
@property(nonatomic,strong) NSString *html;
@property(nonatomic,strong) NSString *workspace;
@property(nonatomic,strong) NSTask *task;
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
    [self send:@{@"type":@"models",@"items":names,@"workspace":self.workspace}];
}
- (void)launch:(NSString *)action args:(NSArray<NSString *> *)params {
    if(self.task){[self send:@{@"type":@"error",@"text":@"A task is already running."}];return;}
    NSTask *task=[NSTask new];
    task.executableURL=[NSURL fileURLWithPath:self.cli];
    task.arguments=[params arrayByAddingObjectsFromArray:@[@"--workspace",self.workspace]];
    NSPipe *pipe=[NSPipe pipe];task.standardOutput=pipe;task.standardError=pipe;
    task.standardInput=[NSFileHandle fileHandleWithNullDevice];
    NSError *error=nil;
    if(![task launchAndReturnError:&error]){[self send:@{@"type":@"error",@"text":error.localizedDescription?:@"Cannot launch core"}];return;}
    self.task=task;
    [self send:@{@"type":@"busy",@"action":action}];
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED,0), ^{
        NSMutableData *buffer=[NSMutableData data];
        NSFileHandle *reader=pipe.fileHandleForReading;
        while(YES) {
            NSData *part=[reader availableData];if(!part.length)break;
            if(buffer.length<1048576){NSUInteger n=MIN(part.length,1048576-buffer.length);[buffer appendBytes:part.bytes length:n];}
        }
        [task waitUntilExit];
        NSString *output=[[NSString alloc]initWithData:buffer encoding:NSUTF8StringEncoding];
        if(!output)output=@"Output contained invalid UTF-8.";
        dispatch_async(dispatch_get_main_queue(), ^{
            self.task=nil;
            [self send:@{@"type":@"result",@"action":action,@"text":output,@"exit":@(task.terminationStatus)}];
            if([action isEqualToString:@"start"])[self models];
        });
    });
}
- (void)userContentController:(WKUserContentController *)controller didReceiveScriptMessage:(WKScriptMessage *)message {
    (void)controller;
    if(!message.frameInfo.mainFrame||![message.body isKindOfClass:NSDictionary.class])return;
    NSDictionary *data=message.body;NSString *action=data[@"action"];
    if(![action isKindOfClass:NSString.class])return;
    if([action isEqualToString:@"stop"]){if(self.task.isRunning)[self.task terminate];return;}
    if(self.task)return;
    if([action isEqualToString:@"choose"]){
        NSOpenPanel *panel=[NSOpenPanel openPanel];panel.canChooseDirectories=YES;panel.canChooseFiles=NO;panel.canCreateDirectories=YES;panel.allowsMultipleSelection=NO;
        if([panel runModal]==NSModalResponseOK){self.workspace=panel.URL.path;[self launch:@"start" args:@[@"start"]];}return;
    }
    if([action isEqualToString:@"start"]){[self launch:@"start" args:@[@"start"]];return;}
    if([action isEqualToString:@"models"]){[self models];return;}
    if([action isEqualToString:@"inspect"]||[action isEqualToString:@"run"]){
        NSString *model=data[@"model"],*prompt=data[@"prompt"];
        if(![model isKindOfClass:NSString.class]||model.length==0)return;
        if([action isEqualToString:@"inspect"]){[self launch:action args:@[@"inspect",@"--model",model]];return;}
        if(![prompt isKindOfClass:NSString.class]||prompt.length==0||[prompt lengthOfBytesUsingEncoding:NSUTF8StringEncoding]>4000)return;
        [self launch:action args:@[@"run",@"--model",model,@"--prompt",prompt]];
    }
}
- (void)webView:(WKWebView *)webView decidePolicyForNavigationAction:(WKNavigationAction *)action decisionHandler:(void (^)(WKNavigationActionPolicy))handler {
    (void)webView;
    NSURL *url=action.request.URL;
    handler(url.isFileURL&&[url.path isEqualToString:self.html]?WKNavigationActionPolicyAllow:WKNavigationActionPolicyCancel);
}
- (void)applicationDidFinishLaunching:(NSNotification *)note {
    (void)note;
    WKWebViewConfiguration *config=[WKWebViewConfiguration new];
    config.websiteDataStore=WKWebsiteDataStore.nonPersistentDataStore;
    [config.userContentController addScriptMessageHandler:self name:@"nativeai"];
    self.web=[[WKWebView alloc] initWithFrame:NSZeroRect configuration:config];self.web.navigationDelegate=self;
    self.window=[[NSWindow alloc] initWithContentRect:NSMakeRect(0,0,1080,760) styleMask:NSWindowStyleMaskTitled|NSWindowStyleMaskClosable|NSWindowStyleMaskResizable|NSWindowStyleMaskMiniaturizable backing:NSBackingStoreBuffered defer:NO];
    self.window.title=@"NativeAI";self.window.minSize=NSMakeSize(680,520);self.window.contentView=self.web;
    [self.window center];[self.window makeKeyAndOrderFront:nil];
    NSURL *url=[NSURL fileURLWithPath:self.html];[self.web loadFileURL:url allowingReadAccessToURL:url.URLByDeletingLastPathComponent];
    [NSApp activateIgnoringOtherApps:YES];
}
- (BOOL)applicationShouldTerminateAfterLastWindowClosed:(NSApplication *)sender{(void)sender;return YES;}
- (void)applicationWillTerminate:(NSNotification *)note{(void)note;if(self.task.isRunning)[self.task terminate];[self.web.configuration.userContentController removeScriptMessageHandlerForName:@"nativeai"];}
@end
int main(int argc,char **argv){
    @autoreleasepool{
        if(argc!=4)return 1;
        NSApplication *app=[NSApplication sharedApplication];[app setActivationPolicy:NSApplicationActivationPolicyRegular];
        __attribute__((objc_precise_lifetime)) NativeWindow *delegate=[NativeWindow new];delegate.cli=[NSString stringWithUTF8String:argv[1]];delegate.html=[NSString stringWithUTF8String:argv[2]];delegate.workspace=[NSString stringWithUTF8String:argv[3]];
        app.delegate=delegate;[app run];return 0;
    }
}
