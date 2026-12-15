#import <Foundation/Foundation.h>
#include <time.h>

/* このMacのローカルフォルダ(複数可)を、LAN上の他機器(Mac/Windows)にWebDAVで公開する。
   ルート("/")には各共有フォルダが名前付きの仮想サブフォルダとして並ぶ。
   Basic認証必須(全フォルダ共通の1組)。パストラバーサル(../)は拒否する。 */
@interface LocalWebDAVServer : NSObject
{
    NSDictionary *shares;   /* { 共有名(NSString) : ローカル絶対パス(NSString) } */
    NSString *authUser;
    NSString *authPassword;
    int listenFd;
    int listenFd6;            /* IPv6の待ち受け(使えない環境では-1) */
    int port;
    BOOL shouldRun;

    /* [2026-09-18追加] 認証失敗を繰り返すクライアントを弾くための簡易な
       レート制限。詳細はrecordAuthFailureForIP:/isRateLimitedForIP:参照 */
    NSMutableDictionary *authFailureCounts; /* { IP(NSString) : {count, windowStart} } */
    NSLock *authFailureLock; /* 複数の接続スレッドから同時に触られるため */

    /* [2026-09-22追加] HTTPS(TLS)対応。ヘッダーにOpenSSLの型を持ち込みたく
       ないため、実体はSSL_CTX*だがvoid*として保持する(.mファイル側だけが
       <openssl/ssl.h>をimportする)。 */
    BOOL useTLS;
    void *sslCtx;                    /* 実体: SSL_CTX* */
    NSMutableDictionary *tlsConnections; /* { fd(NSNumber) : SSL*を包んだNSValue } */
    NSLock *tlsConnectionsLock;
}

- (id)initWithShares:(NSDictionary *)sharesDict user:(NSString *)user password:(NSString *)password useTLS:(BOOL)tls;
- (BOOL)startOnPort:(int)p;
- (void)stop;
- (int)port;

- (void)acceptLoop:(NSNumber *)listenFdNumber;
- (void)aq_setKeepAlive:(BOOL)keep;
- (BOOL)aq_keepAlive;
- (NSString *)aq_connectionHeader;
- (void)handleConnection:(NSDictionary *)connInfo;
- (BOOL)isRateLimitedForIP:(NSString *)ip;
- (void)recordAuthFailureForIP:(NSString *)ip;
- (BOOL)checkAuth:(NSDictionary *)headers method:(NSString *)method path:(NSString *)path;
- (void)sendUnauthorized:(int)fd;
- (BOOL)readRequestHeadFromSocket:(int)fd
                           method:(NSString **)methodOut
                             path:(NSString **)pathOut
                          headers:(NSDictionary **)headersOut
                          pending:(NSMutableData *)buf;
- (BOOL)readBodyFromSocket:(int)fd pending:(NSMutableData *)pending headers:(NSDictionary *)headers
                    toFile:(int)outFd data:(NSMutableData *)outData limit:(unsigned long long)limit;
- (int)aq_readBuffered:(int)fd pending:(NSMutableData *)pending buffer:(uint8_t *)buf length:(int)len;
- (NSString *)aq_readLine:(int)fd pending:(NSMutableData *)pending;
- (BOOL)aq_copyBytes:(unsigned long long)count fromSocket:(int)fd pending:(NSMutableData *)pending
              toFile:(int)outFd data:(NSMutableData *)outData
               limit:(unsigned long long)limit total:(unsigned long long *)total;
- (void)sendBytes:(NSData *)data toSocket:(int)fd;
- (void)sendSimpleStatus:(NSString *)status toSocket:(int)fd;
- (NSString *)localPathForWebDAVPath:(NSString *)path;
- (void)handleOPTIONS:(int)fd;
- (NSString *)responseEntryForHref:(NSString *)href isDir:(BOOL)isDir
                               size:(unsigned long long)size mtime:(time_t)mtime
                               host:(NSString *)host;
- (void)handlePROPFINDRoot:(NSString *)path depth:(NSString *)depth host:(NSString *)host toSocket:(int)fd;
- (void)handlePROPFIND:(NSString *)path depth:(NSString *)depth host:(NSString *)host toSocket:(int)fd;
- (void)handlePROPPATCH:(NSString *)path body:(NSData *)body host:(NSString *)host toSocket:(int)fd;
- (void)handleGET:(NSString *)path toSocket:(int)fd includeBody:(BOOL)includeBody;
- (void)handlePUT:(NSString *)path headers:(NSDictionary *)headers
          pending:(NSMutableData *)pending toSocket:(int)fd;
- (void)handleDELETE:(NSString *)path toSocket:(int)fd;
- (void)handleMKCOL:(NSString *)path toSocket:(int)fd;
- (void)handleLOCK:(NSString *)path toSocket:(int)fd;

/* [2026-09-22追加] HTTPS対応 */
- (BOOL)loadOrCreateCertificateAndKey;
- (int)aq_readSocket:(int)fd buffer:(void *)buf length:(int)len;
- (int)aq_writeSocket:(int)fd buffer:(const void *)buf length:(int)len;

@end
