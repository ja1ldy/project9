/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include <openssl/ssl.h>
#include <openssl/evp.h>
#include <openssl/rand.h>
#include <stdio.h>
#include <string.h>
static int aes_test(void)
{
  static const unsigned char expected[16]={0x03,0x88,0xda,0xce,0x60,0xb6,0xa3,0x92,0xf3,0x28,0xc2,0xb9,0x71,0xb2,0xfe,0x78};
  static const unsigned char tag_expected[16]={0xab,0x6e,0x47,0xd4,0x2c,0xec,0x13,0xbd,0xf5,0x3a,0x67,0xb2,0x12,0x57,0xbd,0xdf};
  unsigned char key[16]={0},iv[12]={0},in[16]={0},out[32],tag[16];
  int n=0,tail=0;
  EVP_CIPHER_CTX *ctx=EVP_CIPHER_CTX_new();
  int ok=ctx && EVP_EncryptInit_ex(ctx,EVP_aes_128_gcm(),NULL,key,iv)==1 &&
      EVP_EncryptUpdate(ctx,out,&n,in,sizeof in)==1 && n==16 &&
      EVP_EncryptFinal_ex(ctx,out+n,&tail)==1 && tail==0 &&
      EVP_CIPHER_CTX_ctrl(ctx,EVP_CTRL_GCM_GET_TAG,sizeof tag,tag)==1 &&
      !memcmp(out,expected,16) && !memcmp(tag,tag_expected,16);
  EVP_CIPHER_CTX_free(ctx);
  return ok;
}
static int derive(EVP_PKEY *key, EVP_PKEY *peer, unsigned char *out, size_t *len)
{
  EVP_PKEY_CTX *ctx=EVP_PKEY_CTX_new(key,NULL);
  int ok=ctx && EVP_PKEY_derive_init(ctx)==1 && EVP_PKEY_derive_set_peer(ctx,peer)==1 &&
      EVP_PKEY_derive(ctx,out,len)==1;
  EVP_PKEY_CTX_free(ctx);
  return ok;
}
static int key_test(int ec)
{
  EVP_PKEY *a=ec?EVP_PKEY_Q_keygen(NULL,NULL,"EC","prime256v1"):EVP_PKEY_Q_keygen(NULL,NULL,"X25519");
  EVP_PKEY *b=ec?EVP_PKEY_Q_keygen(NULL,NULL,"EC","prime256v1"):EVP_PKEY_Q_keygen(NULL,NULL,"X25519");
  unsigned char x[64],y[64];
  size_t xn=sizeof x,yn=sizeof y;
  int ok=a && b && derive(a,b,x,&xn) && derive(b,a,y,&yn) && xn==32 && yn==32 && !memcmp(x,y,xn);
  EVP_PKEY_free(a); EVP_PKEY_free(b);
  OPENSSL_cleanse(x,sizeof x); OPENSSL_cleanse(y,sizeof y);
  return ok;
}
int main(void) {
  static const unsigned char expected[32]={0xba,0x78,0x16,0xbf,0x8f,0x01,0xcf,0xea,0x41,0x41,0x40,0xde,0x5d,0xae,0x22,0x23,0xb0,0x03,0x61,0xa3,0x96,0x17,0x7a,0x9c,0xb4,0x10,0xff,0x61,0xf2,0x00,0x15,0xad};
  unsigned char buf[32]; unsigned int n=0;
  SSL_CTX *ctx;
  if (!EVP_Digest("abc",3,buf,&n,EVP_sha256(),NULL)||n!=32||memcmp(buf,expected,32)) return 1;
  if (RAND_bytes(buf,32)!=1) { puts("openssl entropy unavailable"); return 2; }
  if (!aes_test()) { puts("openssl AES-GCM test failed"); return 5; }
  if (!key_test(0) || !key_test(1)) { puts("openssl key agreement test failed"); return 6; }
  ctx=SSL_CTX_new(TLS_client_method()); if(!ctx) return 3;
  SSL_CTX_set_verify(ctx,SSL_VERIFY_PEER,NULL);
  if(!SSL_CTX_load_verify_locations(ctx,"/etc/ssl/cert.pem",NULL)) return 4;
  SSL_CTX_free(ctx); puts("openssl SHA256 AES-GCM X25519 P256 and TLS context tests passed"); return 0;
}
