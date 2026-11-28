/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include <stdio.h>
#include <string.h>
#include <errno.h>
#include <iconv.h>
#include <dom/dom.h>
#include <libcss/libcss.h>
#include <libutf8proc/utf8proc.h>
#include "bindings/hubbub/parser.h"

static css_error resolve(void *pw, const char *base, lwc_string *rel, lwc_string **abs)
{
  (void)pw;
  (void)base;
  *abs = lwc_string_ref(rel);
  return CSS_OK;
}

int main(void)
{
  char input[] = "\x80\xe9", converted[16], *in = input, *out = converted;
  size_t ilen = sizeof(input)-1, olen = sizeof(converted);
  const char html[] = "<!doctype html><html><body><p id='test'>Hello &amp; world</p></body></html>";
  const char css[] = "p { color: red; margin: 2px; }";
  iconv_t cd = iconv_open("UTF-8", "WINDOWS-1252");
  dom_hubbub_parser_params hp = { .enc = "UTF-8", .fix_enc = true };
  dom_hubbub_parser *parser;
  dom_document *doc;
  dom_element *el;
  dom_string *id, *text;
  css_stylesheet *sheet;
  css_stylesheet_params cp = { .params_version = CSS_STYLESHEET_PARAMS_VERSION_1,
    .level = CSS_LEVEL_3, .charset = "UTF-8", .url = "https://example.com/", .resolve = resolve };
  css_error e;
  if (cd == (iconv_t)-1 || iconv(cd, &in, &ilen, &out, &olen) == (size_t)-1 ||
      ilen || out-converted != 5 || memcmp(converted,"\xe2\x82\xac\xc3\xa9",5)) return 1;
  iconv_close(cd);
  cd = iconv_open("UTF-8", "UTF-8");
  in = "\xff"; ilen = 1; out = converted; olen = sizeof(converted);
  if (cd == (iconv_t)-1 || iconv(cd,&in,&ilen,&out,&olen) != (size_t)-1 || errno != EILSEQ) return 2;
  iconv_close(cd);
  if (dom_hubbub_parser_create(&hp,&parser,&doc) != DOM_HUBBUB_OK ||
      dom_hubbub_parser_parse_chunk(parser,(const uint8_t *)html,strlen(html)) != DOM_HUBBUB_OK ||
      dom_hubbub_parser_completed(parser) != DOM_HUBBUB_OK) return 3;
  dom_hubbub_parser_destroy(parser);
  if (dom_string_create((const uint8_t *)"test",4,&id) != DOM_NO_ERR ||
      dom_document_get_element_by_id(doc,id,&el) != DOM_NO_ERR || !el ||
      dom_node_get_text_content(el,&text) != DOM_NO_ERR || !text ||
      dom_string_byte_length(text) != 13 || memcmp(dom_string_data(text),"Hello & world",13)) return 4;
  dom_string_unref(text); dom_string_unref(id); dom_node_unref(el); dom_node_unref(doc);
  if (css_stylesheet_create(&cp,&sheet) != CSS_OK) return 5;
  e = css_stylesheet_append_data(sheet,(const uint8_t *)css,strlen(css));
  if ((e != CSS_OK && e != CSS_NEEDDATA) || css_stylesheet_data_done(sheet) != CSS_OK) return 6;
  css_stylesheet_destroy(sheet);
  if (utf8proc_category(0x20ac) != UTF8PROC_CATEGORY_SC) return 7;
  puts("iconv, HTML DOM, CSS and Unicode tests passed");
  return 0;
}
