#ifndef BILI_VAULT_H
#define BILI_VAULT_H
#include <openssl/evp.h>
#include <openssl/rand.h>
#include <openssl/crypto.h>
#include <QByteArray>
// The PIN/passphrase never enters QSettings. Only salt, nonce, tag and ciphertext do.
namespace vault {
inline QByteArray transform(bool save,const QByteArray &input,const QByteArray &pass){
    if(input.isEmpty()||input.size()>4096||pass.size()<8||(!save&&input.size()<=44))return QByteArray();
    QByteArray head=save?QByteArray(44,0):input.left(44);
    unsigned char *h=(unsigned char*)head.data(),key[32];
    if(save&&RAND_bytes(h,28)!=1)return QByteArray();
    if(PKCS5_PBKDF2_HMAC(pass.constData(),pass.size(),h,16,120000,EVP_sha256(),32,key)!=1)return QByteArray();
    EVP_CIPHER_CTX *ctx=EVP_CIPHER_CTX_new();
    QByteArray out(input.size()+16,0);
    int n=0,k=0,offset=save?0:44;
    unsigned char *dst=(unsigned char*)out.data();
    bool ok=ctx&&EVP_CipherInit_ex(ctx,EVP_aes_256_gcm(),0,key,h+16,save?1:0)==1&&
        (save||EVP_CIPHER_CTX_ctrl(ctx,EVP_CTRL_GCM_SET_TAG,16,h+28)==1)&&
        EVP_CipherUpdate(ctx,dst,&n,(const unsigned char*)input.constData()+offset,input.size()-offset)==1&&
        EVP_CipherFinal_ex(ctx,dst+n,&k)==1&&
        (!save||EVP_CIPHER_CTX_ctrl(ctx,EVP_CTRL_GCM_GET_TAG,16,h+28)==1);
    if(ctx)EVP_CIPHER_CTX_free(ctx);
    OPENSSL_cleanse(key,sizeof(key));
    if(!ok){out.fill(0);return QByteArray();}
    out.truncate(n+k);
    return save?head+out:out;
}
}
#endif
