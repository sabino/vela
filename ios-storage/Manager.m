// SPDX-License-Identifier: GPL-2.0-only
// Vela's iOS 9 front end. The application runs as mobile and contains no
// account, driver, kernel or network client. Only literal actions cross the
// boundary to the installed Cascadia helper.
#import <UIKit/UIKit.h>
#import <objc/runtime.h>
#include <errno.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>
#include "Capacity.h"

extern char *storageReport(const char *, unsigned, int);
extern void storageApps(void);

static NSString *const AppFile = @"index";
static const char helper[] = "/usr/libexec/cascadia-helper";
static NSDictionary *readStatus(const char *action, BOOL *success) {
    *success = NO;
    int pipes[2];
    if (pipe(pipes) != 0) return nil;
    pid_t pid = -1;
    posix_spawn_file_actions_t ops;
    if (posix_spawn_file_actions_init(&ops)) {
        close(pipes[0]); close(pipes[1]); return nil;
    }
    char *args[] = {(char *)helper, (char *)action, NULL};
    char *env[] = {"PATH=/usr/bin:/bin:/usr/sbin:/sbin","LANG=C",NULL};
    int error = posix_spawn_file_actions_addclose(&ops,pipes[0]) ||
                posix_spawn_file_actions_adddup2(&ops,pipes[1],STDOUT_FILENO) ||
                posix_spawn_file_actions_addclose(&ops,pipes[1]) ||
                posix_spawn(&pid,helper,&ops,NULL,args,env);
    posix_spawn_file_actions_destroy(&ops);
    close(pipes[1]);
    if (error) { close(pipes[0]); return nil; }
    char buf[8192];
    size_t n = 0;
    while (n < sizeof(buf)) {
        ssize_t count=read(pipes[0],buf+n,sizeof(buf)-n);
        if (count < 0 && errno == EINTR) continue;
        if (count <= 0) break;
        n += (size_t)count;
    }
    close(pipes[0]);
    int status;
    while (waitpid(pid,&status,0)<0)
        if (errno!=EINTR) return nil;
    *success = WIFEXITED(status) && WEXITSTATUS(status)==0;
    if (!*success || !n || n>=sizeof(buf) || strcmp(action,"status")) return nil;
    NSData *data=[NSData dataWithBytes:buf length:n];
    id obj=[NSJSONSerialization JSONObjectWithData:data options:0 error:NULL];
    return [obj isKindOfClass:[NSDictionary class]] ? obj : nil;
}
static NSString *encode(id value) {
    if (!value || ![NSJSONSerialization isValidJSONObject:value]) return @"null";
    NSData *data=[NSJSONSerialization dataWithJSONObject:value options:0 error:NULL];
    return data ? [[NSString alloc] initWithData:data encoding:NSUTF8StringEncoding] : @"null";
}

@interface VelaController : UIViewController<UIWebViewDelegate>
@property(nonatomic,strong) UIWebView *web;
@property(nonatomic,strong) NSURL *page;
@property(nonatomic,copy) NSString *pendingPage;
@property(nonatomic) BOOL dark, busy, ready, refreshing, loaded;
@end

@implementation VelaController
- (UIStatusBarStyle)preferredStatusBarStyle {
    return self.dark ? UIStatusBarStyleLightContent : UIStatusBarStyleDefault;
}
- (void)applyTheme:(BOOL)dark {
    self.dark=dark;
    self.web.backgroundColor=dark?[UIColor blackColor]:[UIColor colorWithWhite:0.95 alpha:1];
    [self setNeedsStatusBarAppearanceUpdate];
}
- (void)viewDidLoad {
    [super viewDidLoad];
    self.automaticallyAdjustsScrollViewInsets=NO;
    self.web=[[UIWebView alloc] initWithFrame:self.view.bounds];
    self.web.autoresizingMask=UIViewAutoresizingFlexibleWidth|UIViewAutoresizingFlexibleHeight;
    self.web.opaque=NO;
    self.web.delegate=self;
    self.web.dataDetectorTypes=UIDataDetectorTypeNone;
    self.web.scrollView.bounces=NO;
    [self.view addSubview:self.web];
    [self applyTheme:[[NSUserDefaults standardUserDefaults] boolForKey:@"VelaDark"]];
    [UIDevice currentDevice].batteryMonitoringEnabled=YES;
    self.page=[[NSBundle mainBundle] URLForResource:AppFile withExtension:@"html" subdirectory:@"www"];
    // The ARMv7 SDK stub omits the class symbol. UIWebView provides it on iOS 9.
    Class request = objc_getClass("NSURLRequest");
    if(self.page && request) [self.web loadRequest:[request requestWithURL:self.page]];
}
- (void)js:(NSString *)code {
    if (self.loaded) [self.web stringByEvaluatingJavaScriptFromString:code];
}
- (void)navigate {
    if (!self.loaded || !self.pendingPage) return;
    if ([self.pendingPage isEqual:@"storage"]) [self js:@"cascadiaShowStorage()"];
    if ([self.pendingPage isEqual:@"kernels"]) [self js:@"showPanel('kernels')"];
    if ([self.pendingPage isEqual:@"checks"]) [self js:@"showPanel('checks')"];
    self.pendingPage=nil;
}
- (void)refresh:(unsigned)choice clear:(BOOL)clear {
    if (!self.loaded || self.busy) return;
    if (self.refreshing && !choice && !clear) return;
    self.refreshing=YES;
    if(choice||clear) self.busy=YES;
    float level=[UIDevice currentDevice].batteryLevel;
    dispatch_async(dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT,0),^{
        @autoreleasepool {
            BOOL ok=NO;
            NSDictionary *s=readStatus("status",&ok);
            NSString *status=encode(s);
            char *space=storageReport(s?status.UTF8String:NULL,choice,clear);
            NSString *detail=space?[NSString stringWithUTF8String:space]:@"null";
            free(space);
            BOOL valid=ok && [s[@"root"] boolValue] && [s[@"manifest"] boolValue] &&
                 [s[@"model"] isEqual:@"iPad2,5"] && [s[@"build"] isEqual:@"13G36"] &&
                 [s[@"volumeMiB"] unsignedIntValue] >= 1024 &&
                 [s[@"files"] isKindOfClass:[NSArray class]] && [s[@"files"] count]==5;
            if (valid) for (NSDictionary *file in s[@"files"])
                if (![file isKindOfClass:[NSDictionary class]] || ![file[@"ok"] boolValue]) valid=NO;
            dispatch_async(dispatch_get_main_queue(),^{
                self.refreshing=NO;
                if(choice||clear) self.busy=NO;
                self.ready=valid;
                [self js:[NSString stringWithFormat:@"cascadiaStatus(%@,%.3f);cascadiaSpace(%@)",status,level,detail]];
            });
        }
    });
}
- (void)action:(const char *)verb {
    if (self.busy || self.refreshing || [UIApplication sharedApplication].applicationState!=UIApplicationStateActive) {
        [self js:@"velaResult(false)"]; return;
    }
    self.busy=YES; self.ready=NO;
    [UIApplication sharedApplication].idleTimerDisabled=YES;
    dispatch_async(dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT,0),^{
        BOOL ok;
        readStatus(verb,&ok);
        dispatch_async(dispatch_get_main_queue(),^{
            self.busy=NO;
            [UIApplication sharedApplication].idleTimerDisabled=NO;
            [self js:ok ? @"velaResult(true)" : @"velaResult(false)"];
            [self refresh:0 clear:NO];
        });
    });
}
- (BOOL)webView:(UIWebView *)web shouldStartLoadWithRequest:(NSURLRequest *)req navigationType:(UIWebViewNavigationType)t {
    NSURL *url=req.URL;
    if (url.isFileURL) return [url.path isEqual:self.page.path];
    if (!self.loaded || ![url.scheme isEqual:@"cascadia"]) return NO;
    NSString *cmd=url.resourceSpecifier;
    if ([cmd isEqual:@"status"]) [self refresh:0 clear:NO];
    else if ([cmd isEqual:@"theme-light"]||[cmd isEqual:@"theme-dark"]) {
        BOOL night=[cmd isEqual:@"theme-dark"];
        [[NSUserDefaults standardUserDefaults] setBool:night forKey:@"VelaDark"];
        [self applyTheme:night];
    } else if ([cmd isEqual:@"copy"]) {
        [UIPasteboard generalPasteboard].string=[web stringByEvaluatingJavaScriptFromString:@"logText()"];
    } else if ([cmd isEqual:@"storage-apps"] && !self.busy) storageApps();
    else if ([cmd isEqual:@"storage-clear"]) [self refresh:0 clear:YES];
    else if ([cmd hasPrefix:@"storage-save:"]) {
        const char *v=[cmd substringFromIndex:13].UTF8String;
        size_t n=v ? strlen(v) : 0;
        if(n>=4 && n<=5 && strspn(v,"0123456789")==n)
            [self refresh:(unsigned)strtoul(v,NULL,10) clear:NO];
    } else if ([cmd isEqual:@"boot"]) {
        if (self.ready) [self action:"boot"]; else [self js:@"velaResult(false)"];
    } else if ([cmd isEqual:@"select-vela"]) [self action:"select-vela"];
    else if ([cmd isEqual:@"select-original"]) [self action:"select-original"];
    else if ([cmd isEqual:@"verify"]) [self action:"verify"];
    return NO;
}
- (void)webViewDidFinishLoad:(UIWebView *)web {
    if (self.loaded) return;
    self.loaded=YES;
    [self js:self.dark ? @"velaTheme(true)" : @"velaTheme(false)"];
    [self refresh:0 clear:NO]; [self navigate];
}
@end

@interface VelaApp : UIResponder<UIApplicationDelegate>
@property(nonatomic,strong) UIWindow *window;
@property(nonatomic,strong) VelaController *vc;
@end
@implementation VelaApp
- (BOOL)application:(UIApplication *)application didFinishLaunchingWithOptions:(NSDictionary *)options {
    self.window=[[UIWindow alloc] initWithFrame:[UIScreen mainScreen].bounds];
    self.vc=[VelaController new];
    self.window.rootViewController=self.vc;
    [self.window makeKeyAndVisible];
    return YES;
}
- (BOOL)application:(UIApplication *)app openURL:(NSURL *)url options:(NSDictionary *)options {
    NSString *target=url.host ?: url.resourceSpecifier;
    if (!([url.scheme isEqual:@"vela"]||[url.scheme isEqual:@"cascadia-boot"])) return NO;
    if ([target isEqual:@"storage"]||[target isEqual:@"kernels"]||[target isEqual:@"checks"]) {
        self.vc.pendingPage=target; [self.vc navigate];
    }
    return YES;
}
- (void)applicationWillResignActive:(UIApplication *)app {
    [self.vc js:@"velaCancel()"];
}
- (void)applicationDidBecomeActive:(UIApplication *)app {
    [self.vc refresh:0 clear:NO];
}
@end
int main(int argc,char **argv) {
    @autoreleasepool { return UIApplicationMain(argc,argv,nil,NSStringFromClass([VelaApp class])); }
}
