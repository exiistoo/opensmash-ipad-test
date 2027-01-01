/* The test app's screen: runs lt_run and shows its report, which is also Documents/report.txt. */
#import <Metal/Metal.h>
#import <UIKit/UIKit.h>
#include <stdarg.h>
#include <unistd.h>
#include "layouttest.h"

static UITextView *view;
static NSMutableString *text;
static FILE *report;

void lt_line(const char *fmt, ...) {
    char s[600];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(s, sizeof s, fmt, ap);
    va_end(ap);
    if (report) { fprintf(report, "%s\n", s); fflush(report); }
    NSString *line = [NSString stringWithFormat:@"%s\n", s];
    dispatch_async(dispatch_get_main_queue(), ^{ [text appendString:line]; view.text = text; });
}

int lt_metal(void *memory, size_t bytes) {
    @autoreleasepool {
        id<MTLDevice> device = MTLCreateSystemDefaultDevice();
        id<MTLBuffer> buffer = [device newBufferWithBytesNoCopy:memory length:bytes options:MTLResourceStorageModeShared deallocator:nil];
        if (!buffer) { lt_line("INFO  Metal made no buffer there"); return 0; }
        unsigned char *p = memory;
        for (size_t i = 0; i < bytes / 2; i += 4096) p[i] = (unsigned char)(i >> 12) | 1;
        for (size_t i = bytes / 2; i < bytes; i += 4096) p[i] = 0;
        id<MTLCommandBuffer> commands = [[device newCommandQueue] commandBuffer];
        id<MTLBlitCommandEncoder> blit = [commands blitCommandEncoder];
        [blit copyFromBuffer:buffer sourceOffset:0 toBuffer:buffer destinationOffset:bytes / 2 size:bytes / 2];
        [blit endEncoding];
        [commands commit];
        [commands waitUntilCompleted];
        if (commands.error) { lt_line("INFO  Metal: %s", commands.error.localizedDescription.UTF8String); return 0; }
        for (size_t i = 0; i < bytes / 2; i += 4096) if (p[i + bytes / 2] != ((unsigned char)(i >> 12) | 1)) return 0;
        lt_line("INFO  graphics: %s", device.name.UTF8String);
        return 1;
    }
}

@interface SceneDelegate : UIResponder <UIWindowSceneDelegate>
@property (nonatomic) UIWindow *window;
@end
@implementation SceneDelegate
- (void)scene:(UIScene *)scene willConnectToSession:(UISceneSession *)session options:(UISceneConnectionOptions *)options {
    self.window = [[UIWindow alloc] initWithWindowScene:(UIWindowScene *)scene];
    UIViewController *c = [UIViewController new];
    view = [[UITextView alloc] initWithFrame:c.view.bounds];
    view.autoresizingMask = UIViewAutoresizingFlexibleWidth | UIViewAutoresizingFlexibleHeight;
    view.editable = NO;
    view.font = [UIFont monospacedSystemFontOfSize:15 weight:UIFontWeightRegular];
    c.view.backgroundColor = UIColor.systemBackgroundColor;
    [c.view addSubview:view];
    view.text = text;
    self.window.rootViewController = c;
    [self.window makeKeyAndVisible];
    static dispatch_once_t once;
    dispatch_once(&once, ^{
        dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
            int bad = lt_run();
            lt_line(bad ? "RESULT  %d checks failed" : "RESULT  all checks passed (%d failed)", bad);
        });
    });
}
@end

@interface AppDelegate : UIResponder <UIApplicationDelegate>
@end
@implementation AppDelegate
@end

int main(int argc, char **argv) {
    @autoreleasepool {
        NSString *docs = NSSearchPathForDirectoriesInDomains(NSDocumentDirectory, NSUserDomainMask, YES).firstObject;
        report = fopen([docs stringByAppendingPathComponent:@"report.txt"].fileSystemRepresentation, "w");
        freopen([docs stringByAppendingPathComponent:@"stderr.txt"].fileSystemRepresentation, "w", stderr);
        setvbuf(stderr, NULL, _IONBF, 0);
        text = [NSMutableString stringWithString:@"OpenSmash memory test (no game in this app)\n\n"];
        return UIApplicationMain(argc, argv, nil, NSStringFromClass(AppDelegate.class));
    }
}
