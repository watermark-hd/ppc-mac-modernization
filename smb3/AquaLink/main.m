#import <Cocoa/Cocoa.h>
#import "AppDelegate.h"
#include <signal.h>

int main(int argc, char *argv[])
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];

    /* 切れたソケットへの書き込みでSIGPIPEを受けると、プロセスはクラッシュログも
       残さずに即終了する(Tigerのクラッシュレポーターは記録しない)。
       スリープ復帰後にNASが切ったSMB接続へlibsmb2が書き込んだ時や、共有中に
       相手が転送を途中で打ち切った時に実際に「AquaLinkが黙って落ちる」原因になっていた。
       無視しておけば書き込みはEPIPEのエラーとして返り、通常の失敗として扱える。 */
    signal(SIGPIPE, SIG_IGN);

    [NSApplication sharedApplication];

    AppDelegate *delegate = [[AppDelegate alloc] init];
    [NSApp setDelegate:delegate];

    [NSApp run];

    [delegate release];
    [pool release];
    return 0;
}
