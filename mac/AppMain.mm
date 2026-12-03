#import <Cocoa/Cocoa.h>
#import <WebKit/WebKit.h>
#include <signal.h>
#include <unistd.h>

@interface BoardAppDelegate : NSObject <NSApplicationDelegate, NSWindowDelegate, WKNavigationDelegate>
@property (strong, nonatomic) NSWindow *window;
@property (strong, nonatomic) WKWebView *webView;
@property (strong, nonatomic) NSTask *serverTask;
@property (strong, nonatomic) NSPipe *stdoutPipe;
@property (strong, nonatomic) NSPipe *stderrPipe;
@property (copy, nonatomic) NSString *serverURL;
@property (assign, nonatomic) BOOL loaded;
@end

static NSString *const kSplashHTML =
@"<!DOCTYPE html><html lang='zh-CN'><head><meta charset='utf-8'><style>"
 "html,body{margin:0;height:100%;background:#171614;color:#f3ede2;"
 "font-family:-apple-system,BlinkMacSystemFont,'PingFang SC',sans-serif;"
 "display:flex;align-items:center;justify-content:center;}"
 ".box{text-align:center;}.mark{width:64px;height:64px;margin:0 auto 16px;"
 "border-radius:16px;background:linear-gradient(145deg,#e5a94c,#b56d1c);"
 "color:#1c150c;font-size:36px;font-weight:800;display:flex;align-items:center;"
 "justify-content:center;font-family:'STKaiti','Kaiti SC',serif;}"
 ".sub{color:#a69c8e;font-size:13px;margin-top:8px;}"
 "</style></head><body><div class='box'><div class='mark'>弈</div>"
 "<div style='font-size:17px;font-weight:700;'>弈策 · 三合一棋类 AI 工作室</div>"
 "<div class='sub'>正在启动本地 C++17 棋类引擎...</div></div></body></html>";

@implementation BoardAppDelegate

- (void)setupMainMenu {
    NSMenu *mainMenu = [[NSMenu alloc] init];

    // App menu
    NSMenuItem *appItem = [[NSMenuItem alloc] init];
    [mainMenu addItem:appItem];
    NSMenu *appMenu = [[NSMenu alloc] initWithTitle:@"弈策AI棋盘"];
    [appMenu addItemWithTitle:@"关于 弈策AI棋盘"
                       action:@selector(orderFrontStandardAboutPanel:)
                keyEquivalent:@""];
    [appMenu addItem:[NSMenuItem separatorItem]];
    [appMenu addItemWithTitle:@"隐藏 弈策AI棋盘"
                       action:@selector(hide:)
                keyEquivalent:@"h"];
    [appMenu addItem:[NSMenuItem separatorItem]];
    [appMenu addItemWithTitle:@"退出 弈策AI棋盘"
                       action:@selector(terminate:)
                keyEquivalent:@"q"];
    [appItem setSubmenu:appMenu];

    // View / Window actions
    NSMenuItem *viewItem = [[NSMenuItem alloc] init];
    [mainMenu addItem:viewItem];
    NSMenu *viewMenu = [[NSMenu alloc] initWithTitle:@"窗口"];
    NSMenuItem *reloadItem = [[NSMenuItem alloc] initWithTitle:@"重新加载界面"
                                                        action:@selector(reloadPage:)
                                                 keyEquivalent:@"r"];
    reloadItem.keyEquivalentModifierMask = NSEventModifierFlagCommand;
    [viewMenu addItem:reloadItem];

    NSMenuItem *browserItem = [[NSMenuItem alloc] initWithTitle:@"在默认浏览器中打开"
                                                         action:@selector(openInBrowser:)
                                                  keyEquivalent:@"b"];
    browserItem.keyEquivalentModifierMask = NSEventModifierFlagCommand;
    [viewMenu addItem:browserItem];

    [viewMenu addItem:[NSMenuItem separatorItem]];
    [viewMenu addItemWithTitle:@"最小化" action:@selector(performMiniaturize:) keyEquivalent:@"m"];
    [viewMenu addItemWithTitle:@"关闭窗口" action:@selector(performClose:) keyEquivalent:@"w"];
    [viewItem setSubmenu:viewMenu];

    [NSApp setMainMenu:mainMenu];
}

- (void)reloadPage:(id)sender {
    if (self.serverURL.length > 0) {
        [self.webView loadRequest:[NSURLRequest requestWithURL:[NSURL URLWithString:self.serverURL]]];
    }
}

- (void)openInBrowser:(id)sender {
    if (self.serverURL.length > 0) {
        [[NSWorkspace sharedWorkspace] openURL:[NSURL URLWithString:self.serverURL]];
    }
}

- (void)showErrorHTML:(NSString *)message {
    NSString *escaped = [[message stringByReplacingOccurrencesOfString:@"&" withString:@"&amp;"]
        stringByReplacingOccurrencesOfString:@"<" withString:@"&lt;"];
    NSString *html = [NSString stringWithFormat:
        @"<!DOCTYPE html><html lang='zh-CN'><head><meta charset='utf-8'><style>"
         "body{margin:0;padding:40px;background:#171614;color:#f3ede2;"
         "font-family:-apple-system,'PingFang SC',sans-serif;}"
         "pre{background:#272420;padding:16px;border-radius:10px;color:#fca5a5;white-space:pre-wrap;}"
         "</style></head><body><h2>本地引擎启动失败</h2><pre>%@</pre></body></html>",
        escaped];
    dispatch_async(dispatch_get_main_queue(), ^{
        [self.webView loadHTMLString:html baseURL:nil];
    });
}

- (void)startBackendServer {
    NSString *resDir = [[NSBundle mainBundle] resourcePath];
    NSString *serverScript = [resDir stringByAppendingPathComponent:@"server.py"];
    if (![[NSFileManager defaultManager] fileExistsAtPath:serverScript]) {
        [self showErrorHTML:[NSString stringWithFormat:@"找不到服务端脚本：%@", serverScript]];
        return;
    }

    // Locate Python 3 binary
    NSArray<NSString *> *pyCandidates = @[
        @"/usr/bin/python3",
        @"/opt/homebrew/bin/python3",
        @"/usr/local/bin/python3"
    ];
    NSString *pythonPath = nil;
    for (NSString *p in pyCandidates) {
        if ([[NSFileManager defaultManager] isExecutableFileAtPath:p]) {
            pythonPath = p;
            break;
        }
    }
    if (!pythonPath) {
        [self showErrorHTML:@"本机未找到 python3 可执行文件。"];
        return;
    }

    NSTask *task = [[NSTask alloc] init];
    task.executableURL = [NSURL fileURLWithPath:pythonPath];
    task.currentDirectoryURL = [NSURL fileURLWithPath:resDir];
    task.arguments = @[
        @"-u",
        serverScript,
        @"--port", @"0",
        @"--no-browser",
        @"--ready-line",
        @"--parent-pid", [NSString stringWithFormat:@"%d", getpid()]
    ];

    NSPipe *outPipe = [NSPipe pipe];
    NSPipe *errPipe = [NSPipe pipe];
    task.standardOutput = outPipe;
    task.standardError = errPipe;
    self.stdoutPipe = outPipe;
    self.stderrPipe = errPipe;
    self.serverTask = task;

    __weak BoardAppDelegate *weakSelf = self;
    NSMutableString *buffer = [NSMutableString string];
    outPipe.fileHandleForReading.readabilityHandler = ^(NSFileHandle *handle) {
        NSData *data = [handle availableData];
        if (data.length == 0) {
            handle.readabilityHandler = nil;
            return;
        }
        NSString *chunk = [[NSString alloc] initWithData:data encoding:NSUTF8StringEncoding];
        if (!chunk) return;
        [buffer appendString:chunk];
        NSArray<NSString *> *lines = [buffer componentsSeparatedByString:@"\n"];
        if (lines.count > 1) {
            [buffer setString:lines.lastObject];
            for (NSUInteger i = 0; i + 1 < lines.count; ++i) {
                NSString *trimmed = [lines[i] stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceAndNewlineCharacterSet]];
                if ([trimmed hasPrefix:@"READY http://"]) {
                    NSString *url = [trimmed substringFromIndex:6];
                    BoardAppDelegate *strongSelf = weakSelf;
                    if (strongSelf && !strongSelf.loaded) {
                        strongSelf.loaded = YES;
                        strongSelf.serverURL = url;
                        dispatch_async(dispatch_get_main_queue(), ^{
                            NSURLRequest *req = [NSURLRequest requestWithURL:[NSURL URLWithString:url]];
                            [strongSelf.webView loadRequest:req];
                        });
                    }
                }
            }
        }
    };

    task.terminationHandler = ^(NSTask *t) {
        BoardAppDelegate *strongSelf = weakSelf;
        if (!strongSelf || strongSelf.loaded) return;
        NSData *errData = [strongSelf.stderrPipe.fileHandleForReading readDataToEndOfFile];
        NSString *errStr = [[NSString alloc] initWithData:errData encoding:NSUTF8StringEncoding] ?: @"Unknown error";
        [strongSelf showErrorHTML:[NSString stringWithFormat:@"后端进程提前退出 (code=%d):\n%@", t.terminationStatus, errStr]];
    };

    NSError *err = nil;
    if (![task launchAndReturnError:&err]) {
        [self showErrorHTML:[NSString stringWithFormat:@"无法启动本地服务：%@", err.localizedDescription]];
    }
}

- (void)stopBackendServer {
    if (self.stdoutPipe) {
        self.stdoutPipe.fileHandleForReading.readabilityHandler = nil;
    }
    if (self.serverTask && self.serverTask.isRunning) {
        [self.serverTask terminate];
        // Wait briefly for clean shutdown so native board_engine exits gracefully
        for (int i = 0; i < 15 && self.serverTask.isRunning; ++i) {
            usleep(40000);
        }
        if (self.serverTask.isRunning) {
            kill(self.serverTask.processIdentifier, SIGKILL);
        }
    }
    self.serverTask = nil;
}

- (void)applicationDidFinishLaunching:(NSNotification *)notification {
    [self setupMainMenu];

    NSScreen *screen = [NSScreen mainScreen];
    NSRect visible = screen ? screen.visibleFrame : NSMakeRect(0, 0, 1440, 900);
    CGFloat w = MIN(1260.0, visible.size.width - 48.0);
    CGFloat h = MIN(880.0, visible.size.height - 48.0);
    NSRect frame = NSMakeRect(
        visible.origin.x + (visible.size.width - w) / 2.0,
        visible.origin.y + (visible.size.height - h) / 2.0,
        w, h
    );

    NSWindowStyleMask style =
        NSWindowStyleMaskTitled |
        NSWindowStyleMaskClosable |
        NSWindowStyleMaskMiniaturizable |
        NSWindowStyleMaskResizable;

    self.window = [[NSWindow alloc] initWithContentRect:frame
                                              styleMask:style
                                                backing:NSBackingStoreBuffered
                                                  defer:NO];
    self.window.title = @"弈策 · 三合一棋类 AI 工作室";
    self.window.minSize = NSMakeSize(860, 680);
    self.window.delegate = self;
    self.window.backgroundColor = [NSColor colorWithRed:0.09 green:0.086 blue:0.078 alpha:1.0];
    if (@available(macOS 10.14, *)) {
        self.window.appearance = [NSAppearance appearanceNamed:NSAppearanceNameDarkAqua];
    }

    WKWebViewConfiguration *cfg = [[WKWebViewConfiguration alloc] init];
    self.webView = [[WKWebView alloc] initWithFrame:self.window.contentView.bounds configuration:cfg];
    self.webView.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
    self.webView.navigationDelegate = self;
    [self.webView setValue:@NO forKey:@"drawsBackground"];
    [self.webView loadHTMLString:kSplashHTML baseURL:nil];

    [self.window.contentView addSubview:self.webView];
    [self.window makeKeyAndOrderFront:nil];
    [NSApp activateIgnoringOtherApps:YES];

    [self startBackendServer];
}

- (BOOL)applicationShouldTerminateAfterLastWindowClosed:(NSApplication *)sender {
    return YES;
}

- (void)applicationWillTerminate:(NSNotification *)notification {
    [self stopBackendServer];
}

@end

int main(int argc, const char *argv[]) {
    @autoreleasepool {
        NSApplication *app = [NSApplication sharedApplication];
        [app setActivationPolicy:NSApplicationActivationPolicyRegular];
        BoardAppDelegate *delegate = [[BoardAppDelegate alloc] init];
        app.delegate = delegate;
        [app run];
    }
    return 0;
}
