/* SPDX-License-Identifier: GPL-3.0-or-later
 * A stand-in for the launcher, to test its Play alone: an app with scenes and a page of its own, whose button (or two seconds) calls opensmash_play_game. */
#import <UIKit/UIKit.h>
extern int opensmash_play_game(const char *documents, const char *environment);

@interface Page : UIViewController @end
@implementation Page { BOOL played; UILabel *say; }
- (void)viewDidLoad {
    [super viewDidLoad];
    self.view.backgroundColor = UIColor.systemIndigoColor;
    say = [[UILabel alloc] initWithFrame:CGRectMake(60, 60, 900, 60)];
    say.text = @"Play test: the game starts by itself"; say.textColor = UIColor.whiteColor; say.font = [UIFont systemFontOfSize:32];
    [self.view addSubview:say];
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 2 * NSEC_PER_SEC), dispatch_get_main_queue(), ^{ [self play]; });
}
- (void)play {
    if (played) return;
    played = YES;
    NSString *documents = NSSearchPathForDirectoriesInDomains(NSDocumentDirectory, NSUserDomainMask, YES)[0];
    int code = opensmash_play_game(documents.UTF8String, "SSBU_DISCORD=0\n");
    say.text = code ? @"It could not start: log-start.txt" : @"Starting";
}
- (BOOL)prefersStatusBarHidden { return YES; }
@end

@interface Scene : UIResponder <UIWindowSceneDelegate> @property (strong, nonatomic) UIWindow *window; @end
@implementation Scene
- (void)scene:(UIScene *)scene willConnectToSession:(UISceneSession *)session options:(UISceneConnectionOptions *)options {
    self.window = [[UIWindow alloc] initWithWindowScene:(UIWindowScene *)scene];
    self.window.rootViewController = [Page new];
    [self.window makeKeyAndVisible];
}
@end

@interface App : UIResponder <UIApplicationDelegate> @end
@implementation App
- (UISceneConfiguration *)application:(UIApplication *)application configurationForConnectingSceneSession:(UISceneSession *)session options:(UISceneConnectionOptions *)options {
    UISceneConfiguration *c = [[UISceneConfiguration alloc] initWithName:@"Default" sessionRole:session.role];
    c.delegateClass = Scene.class;
    return c;
}
@end

int main(int argc, char **argv) { @autoreleasepool { return UIApplicationMain(argc, argv, nil, NSStringFromClass(App.class)); } }
