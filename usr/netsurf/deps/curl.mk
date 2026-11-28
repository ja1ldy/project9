P9_CURL := usr/netsurf/deps/curl
P9_CURL_SRC := altsvc.c amigaos.c api.c bufq.c bufref.c cf-h1-proxy.c cf-h2-proxy.c cf-haproxy.c cf-https-connect.c cf-ip-happy.c cf-recvbuf.c cf-setup.c cf-socket.c cfilters.c conncache.c connect.c content_encoding.c cookie.c creds.c cshutdn.c curl_addrinfo.c curl_fnmatch.c curl_fopen.c curl_get_line.c curl_gethostname.c curl_gssapi.c curl_memrchr.c curl_range.c curl_refcount.c curl_sasl.c curl_sha512_256.c curl_share.c curl_sspi.c curl_threads.c curl_trc.c cw-out.c cw-pause.c dict.c dynhds.c easy.c easygetopt.c easyoptions.c escape.c fake_addrinfo.c file.c fileinfo.c formdata.c frzn_strs.c ftp.c ftplistparser.c getenv.c getinfo.c gopher.c hash.c headers.c hmac.c hsts.c http.c http1.c http2.c http_aws_sigv4.c http_httpsig.c curl_ed25519.c http_chunks.c http_digest.c http_negotiate.c http_proxy.c idn.c if2ip.c imap.c ldap.c llist.c macos.c md5.c memdebug.c mime.c mprintf.c mqtt.c multi.c multi_ev.c multi_ntfy.c netrc.c ngh2_shim.c openldap.c parsedate.c peer.c pingpong.c pop3.c progress.c protocol.c proxy.c psl.c ptrarray.c rand.c ratelimit.c request.c rtsp.c select.c sendf.c setopt.c sha256.c slist.c smtp.c socketpair.c socks.c socks_gssapi.c socks_sspi.c splay.c strcase.c strequal.c strerror.c telnet.c tftp.c thrdpool.c thrdqueue.c transfer.c u8_strset.c u32_ptrset.c uint-bset.c uint-spbset.c uint-table.c url.c urlapi.c version.c ws.c vauth/cleartext.c vauth/cram.c vauth/digest.c vauth/digest_sspi.c vauth/gsasl.c vauth/krb5_gssapi.c vauth/krb5_sspi.c vauth/oauth2.c vauth/spnego_gssapi.c vauth/spnego_sspi.c vauth/vauth.c vdns/asyn-ares.c vdns/asyn-base.c vdns/asyn-thrdd.c vdns/cf-dns.c vdns/dnscache.c vdns/doh.c vdns/hostip.c vdns/hostip4.c vdns/hostip6.c vdns/httpsrr.c vtls/apple.c vtls/cipher_suite.c vtls/gtls.c vtls/hostcheck.c vtls/keylog.c vtls/mbedtls.c vtls/openssl.c vtls/rustls.c vtls/schannel.c vtls/schannel_verify.c vtls/vtls.c vtls/vtls_config.c vtls/vtls_scache.c vtls/vtls_spack.c vtls/wolfssl.c vtls/x509asn1.c vquic/capsule.c vquic/cf-capsule.c vquic/cf-ngtcp2.c vquic/cf-ngtcp2-cmn.c vquic/cf-ngtcp2-proxy.c vquic/cf-quiche.c vquic/ngtcp2_shim.c vquic/vquic.c vquic/vquic-tls.c vssh/libssh.c vssh/libssh2.c vssh/vssh.c curlx/base64.c curlx/basename.c curlx/dynbuf.c curlx/win32-fopen.c curlx/inet_ntop.c curlx/inet_pton.c curlx/multibyte.c curlx/nonblock.c curlx/snprintf.c curlx/strcopy.c curlx/strdup.c curlx/strerr.c curlx/strparse.c curlx/timediff.c curlx/timeval.c curlx/version_win32.c curlx/wait.c curlx/warnless.c curlx/winapi.c
P9_CURL_HDR := curl.h curlver.h easy.h header.h mprintf.h multi.h options.h stdcheaders.h system.h typecheck-gcc.h urlapi.h websockets.h
P9_CURL_OBJ := $(addprefix $(BUILD)/browser/curl/,$(P9_CURL_SRC:.c=.o))
P9_CURL_HEADERS := $(addprefix $(SDK)/include/curl/,$(P9_CURL_HDR))
SDK_FILES += $(SDK)/libcurl.a $(P9_CURL_HEADERS) $(SDK)/libcurl-COPYING
$(BUILD)/browser/curl/%.o: $(P9_CURL)/lib/%.c $(P9_CURL)/lib/curl_config.h $(SDK)/include/.ready $(BUILD)/browser/openssl-headers.ready $(SDK)/include/zlib.h $(SDK)/include/zconf.h
	$(Q)mkdir -p $(@D)
	$(Q)$(CC) $(SDK_CFLAGS) -I$(P9_CURL)/include -I$(P9_CURL)/lib -DHAVE_CONFIG_H -DBUILDING_LIBCURL -DCURL_STATICLIB -D__project9__ -U__linux__ -U__linux -Ulinux -Os -g0 -c -o $@ $<
$(SDK)/libcurl.a: $(P9_CURL_OBJ)
	$(Q)rm -f $@
	$(Q)$(AR) rcs $@ $^
$(P9_CURL_HEADERS): $(SDK)/include/curl/%: $(P9_CURL)/include/curl/% $(SDK)/include/.ready
	$(Q)mkdir -p $(@D)
	$(Q)cp $< $@
$(SDK)/libcurl-COPYING: $(P9_CURL)/COPYING
	$(Q)mkdir -p $(@D)
	$(Q)cp $< $@
$(BUILD)/browser/curltest.o: usr/bin/curltest.c $(P9_CURL_HEADERS)
	$(Q)mkdir -p $(@D)
	$(Q)$(CC) $(SDK_CFLAGS) -DCURL_STATICLIB -Os -c -o $@ $<
P9_CURL_LINK := $(SDK)/libcurl.a $(P9_SSL_ARCHIVES) $(SDK)/libz.a $(SDK)/libm.a $(SDK)/libc.a
$(BUILD)/bin/curltest: $(BUILD)/browser/curltest.o $(P9_CURL_LINK) $(SDK)/crt0.o $(SDK)/user.ld
	$(Q)mkdir -p $(@D)
	$(Q)$(SMALL_LINK) -s --gc-sections -T $(SDK)/user.ld -o $@ $(SDK)/crt0.o $< --start-group $(P9_CURL_LINK) --end-group
