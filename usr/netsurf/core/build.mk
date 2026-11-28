# Project9 contributions are under ISC. See LICENSE for scope and upstream terms.
NSCORE := usr/netsurf/core
ICONV := usr/netsurf/deps/iconv
SDK_FILES += $(SDK)/libiconv.a $(SDK)/include/iconv.h $(SDK)/libiconv-COPYING.LIB
$(BUILD)/browser/iconv/%.o: $(ICONV)/lib/%.c $(wildcard $(ICONV)/lib/*.h) $(SDK)/include/.ready
	$(Q)mkdir -p $(@D)
	$(Q)$(CC) $(SDK_CFLAGS) -I$(ICONV) -I$(ICONV)/lib -O2 -g0 -c -o $@ $<
$(SDK)/libiconv.a: $(BUILD)/browser/iconv/iconv.o $(BUILD)/browser/iconv/localcharset.o
	$(Q)rm -f $@
	$(Q)$(AR) rcs $@ $^
$(SDK)/include/iconv.h: $(ICONV)/iconv.h $(SDK)/include/.ready
	$(Q)cp $< $@
$(SDK)/libiconv-COPYING.LIB: $(ICONV)/COPYING.LIB
	$(Q)mkdir -p $(@D)
	$(Q)cp $< $@
LIBWAPCAPLET_SRC := src/libwapcaplet.c
LIBWAPCAPLET_OBJ := $(addprefix $(BUILD)/browser/libwapcaplet/,$(LIBWAPCAPLET_SRC:.c=.o))
LIBWAPCAPLET_HDR := libwapcaplet/libwapcaplet.h
SDK_FILES += $(SDK)/libwapcaplet.a $(SDK)/libwapcaplet-COPYING $(addprefix $(SDK)/include/,$(LIBWAPCAPLET_HDR))
$(BUILD)/browser/libwapcaplet/%.o: $(NSCORE)/libwapcaplet/%.c $(SDK)/include/.ready $(SDK)/include/iconv.h
	$(Q)mkdir -p $(@D)
	$(Q)$(CC) $(SDK_CFLAGS) -I$(NSCORE)/libwapcaplet/include -I$(NSCORE)/libnsbmp/include -I$(NSCORE)/libnsgif/include -I$(NSCORE)/libutf8proc/include -I$(NSCORE)/libutf8proc/include/libutf8proc -I$(NSCORE)/libparserutils/include -I$(NSCORE)/libhubbub/include -I$(NSCORE)/libcss/include -I$(NSCORE)/libdom/include -I$(NSCORE)/librosprite/include -I$(NSCORE)/libwapcaplet/src -I$(NSCORE)/libwapcaplet -I$(NSCORE)/libwapcaplet/bindings -D_DEFAULT_SOURCE -D_BSD_SOURCE -DUTF8PROC_STATIC -D_ALIGNED="__attribute__((aligned))" -DSTMTEXPR=1 -O2 -g0 -c -o $@ $<
$(SDK)/libwapcaplet.a: $(LIBWAPCAPLET_OBJ)
	$(Q)rm -f $@
	$(Q)$(AR) rcs $@ $^
$(addprefix $(SDK)/include/,$(LIBWAPCAPLET_HDR)): $(SDK)/include/%: $(NSCORE)/libwapcaplet/include/% $(SDK)/include/.ready
	$(Q)mkdir -p $(@D)
	$(Q)cp $< $@
$(SDK)/libwapcaplet-COPYING: $(NSCORE)/libwapcaplet/COPYING
	$(Q)mkdir -p $(@D)
	$(Q)cp $< $@
LIBNSBMP_SRC := src/libnsbmp.c
LIBNSBMP_OBJ := $(addprefix $(BUILD)/browser/libnsbmp/,$(LIBNSBMP_SRC:.c=.o))
LIBNSBMP_HDR := libnsbmp.h
SDK_FILES += $(SDK)/libnsbmp.a $(SDK)/libnsbmp-COPYING $(addprefix $(SDK)/include/,$(LIBNSBMP_HDR))
$(BUILD)/browser/libnsbmp/%.o: $(NSCORE)/libnsbmp/%.c $(SDK)/include/.ready $(SDK)/include/iconv.h
	$(Q)mkdir -p $(@D)
	$(Q)$(CC) $(SDK_CFLAGS) -I$(NSCORE)/libwapcaplet/include -I$(NSCORE)/libnsbmp/include -I$(NSCORE)/libnsgif/include -I$(NSCORE)/libutf8proc/include -I$(NSCORE)/libutf8proc/include/libutf8proc -I$(NSCORE)/libparserutils/include -I$(NSCORE)/libhubbub/include -I$(NSCORE)/libcss/include -I$(NSCORE)/libdom/include -I$(NSCORE)/librosprite/include -I$(NSCORE)/libnsbmp/src -I$(NSCORE)/libnsbmp -I$(NSCORE)/libnsbmp/bindings -D_DEFAULT_SOURCE -D_BSD_SOURCE -DUTF8PROC_STATIC -D_ALIGNED="__attribute__((aligned))" -DSTMTEXPR=1 -O2 -g0 -c -o $@ $<
$(SDK)/libnsbmp.a: $(LIBNSBMP_OBJ)
	$(Q)rm -f $@
	$(Q)$(AR) rcs $@ $^
$(addprefix $(SDK)/include/,$(LIBNSBMP_HDR)): $(SDK)/include/%: $(NSCORE)/libnsbmp/include/% $(SDK)/include/.ready
	$(Q)mkdir -p $(@D)
	$(Q)cp $< $@
$(SDK)/libnsbmp-COPYING: $(NSCORE)/libnsbmp/COPYING
	$(Q)mkdir -p $(@D)
	$(Q)cp $< $@
LIBNSGIF_SRC := src/gif.c src/lzw.c
LIBNSGIF_OBJ := $(addprefix $(BUILD)/browser/libnsgif/,$(LIBNSGIF_SRC:.c=.o))
LIBNSGIF_HDR := nsgif.h
SDK_FILES += $(SDK)/libnsgif.a $(SDK)/libnsgif-COPYING $(addprefix $(SDK)/include/,$(LIBNSGIF_HDR))
$(BUILD)/browser/libnsgif/%.o: $(NSCORE)/libnsgif/%.c $(SDK)/include/.ready $(SDK)/include/iconv.h
	$(Q)mkdir -p $(@D)
	$(Q)$(CC) $(SDK_CFLAGS) -I$(NSCORE)/libwapcaplet/include -I$(NSCORE)/libnsbmp/include -I$(NSCORE)/libnsgif/include -I$(NSCORE)/libutf8proc/include -I$(NSCORE)/libutf8proc/include/libutf8proc -I$(NSCORE)/libparserutils/include -I$(NSCORE)/libhubbub/include -I$(NSCORE)/libcss/include -I$(NSCORE)/libdom/include -I$(NSCORE)/librosprite/include -I$(NSCORE)/libnsgif/src -I$(NSCORE)/libnsgif -I$(NSCORE)/libnsgif/bindings -D_DEFAULT_SOURCE -D_BSD_SOURCE -DUTF8PROC_STATIC -D_ALIGNED="__attribute__((aligned))" -DSTMTEXPR=1 -O2 -g0 -c -o $@ $<
$(SDK)/libnsgif.a: $(LIBNSGIF_OBJ)
	$(Q)rm -f $@
	$(Q)$(AR) rcs $@ $^
$(addprefix $(SDK)/include/,$(LIBNSGIF_HDR)): $(SDK)/include/%: $(NSCORE)/libnsgif/include/% $(SDK)/include/.ready
	$(Q)mkdir -p $(@D)
	$(Q)cp $< $@
$(SDK)/libnsgif-COPYING: $(NSCORE)/libnsgif/COPYING
	$(Q)mkdir -p $(@D)
	$(Q)cp $< $@
LIBUTF8PROC_SRC := src/utf8proc.c
LIBUTF8PROC_OBJ := $(addprefix $(BUILD)/browser/libutf8proc/,$(LIBUTF8PROC_SRC:.c=.o))
LIBUTF8PROC_HDR := libutf8proc/utf8proc.h
SDK_FILES += $(SDK)/libutf8proc.a $(SDK)/libutf8proc-LICENSE.md $(addprefix $(SDK)/include/,$(LIBUTF8PROC_HDR))
$(BUILD)/browser/libutf8proc/%.o: $(NSCORE)/libutf8proc/%.c $(SDK)/include/.ready $(SDK)/include/iconv.h
	$(Q)mkdir -p $(@D)
	$(Q)$(CC) $(SDK_CFLAGS) -I$(NSCORE)/libwapcaplet/include -I$(NSCORE)/libnsbmp/include -I$(NSCORE)/libnsgif/include -I$(NSCORE)/libutf8proc/include -I$(NSCORE)/libutf8proc/include/libutf8proc -I$(NSCORE)/libparserutils/include -I$(NSCORE)/libhubbub/include -I$(NSCORE)/libcss/include -I$(NSCORE)/libdom/include -I$(NSCORE)/librosprite/include -I$(NSCORE)/libutf8proc/src -I$(NSCORE)/libutf8proc -I$(NSCORE)/libutf8proc/bindings -D_DEFAULT_SOURCE -D_BSD_SOURCE -DUTF8PROC_STATIC -D_ALIGNED="__attribute__((aligned))" -DSTMTEXPR=1 -O2 -g0 -c -o $@ $<
$(SDK)/libutf8proc.a: $(LIBUTF8PROC_OBJ)
	$(Q)rm -f $@
	$(Q)$(AR) rcs $@ $^
$(addprefix $(SDK)/include/,$(LIBUTF8PROC_HDR)): $(SDK)/include/%: $(NSCORE)/libutf8proc/include/% $(SDK)/include/.ready
	$(Q)mkdir -p $(@D)
	$(Q)cp $< $@
$(SDK)/libutf8proc-LICENSE.md: $(NSCORE)/libutf8proc/LICENSE.md
	$(Q)mkdir -p $(@D)
	$(Q)cp $< $@
LIBPARSERUTILS_SRC := src/charset/aliases.c src/charset/codec.c src/charset/codecs/codec_8859.c src/charset/codecs/codec_ascii.c src/charset/codecs/codec_ext8.c src/charset/codecs/codec_utf16.c src/charset/codecs/codec_utf8.c src/charset/encodings/utf16.c src/charset/encodings/utf8.c src/input/filter.c src/input/inputstream.c src/utils/buffer.c src/utils/errors.c src/utils/stack.c src/utils/vector.c
LIBPARSERUTILS_OBJ := $(addprefix $(BUILD)/browser/libparserutils/,$(LIBPARSERUTILS_SRC:.c=.o))
LIBPARSERUTILS_HDR := parserutils/charset/codec.h parserutils/charset/mibenum.h parserutils/charset/utf16.h parserutils/charset/utf8.h parserutils/errors.h parserutils/functypes.h parserutils/input/inputstream.h parserutils/parserutils.h parserutils/types.h parserutils/utils/buffer.h parserutils/utils/stack.h parserutils/utils/vector.h
SDK_FILES += $(SDK)/libparserutils.a $(SDK)/libparserutils-COPYING $(addprefix $(SDK)/include/,$(LIBPARSERUTILS_HDR))
$(BUILD)/browser/libparserutils/%.o: $(NSCORE)/libparserutils/%.c $(SDK)/include/.ready $(SDK)/include/iconv.h
	$(Q)mkdir -p $(@D)
	$(Q)$(CC) $(SDK_CFLAGS) -I$(NSCORE)/libwapcaplet/include -I$(NSCORE)/libnsbmp/include -I$(NSCORE)/libnsgif/include -I$(NSCORE)/libutf8proc/include -I$(NSCORE)/libutf8proc/include/libutf8proc -I$(NSCORE)/libparserutils/include -I$(NSCORE)/libhubbub/include -I$(NSCORE)/libcss/include -I$(NSCORE)/libdom/include -I$(NSCORE)/librosprite/include -I$(NSCORE)/libparserutils/src -I$(NSCORE)/libparserutils -I$(NSCORE)/libparserutils/bindings -D_DEFAULT_SOURCE -D_BSD_SOURCE -DUTF8PROC_STATIC -D_ALIGNED="__attribute__((aligned))" -DSTMTEXPR=1 -O2 -g0 -c -o $@ $<
$(SDK)/libparserutils.a: $(LIBPARSERUTILS_OBJ)
	$(Q)rm -f $@
	$(Q)$(AR) rcs $@ $^
$(addprefix $(SDK)/include/,$(LIBPARSERUTILS_HDR)): $(SDK)/include/%: $(NSCORE)/libparserutils/include/% $(SDK)/include/.ready
	$(Q)mkdir -p $(@D)
	$(Q)cp $< $@
$(SDK)/libparserutils-COPYING: $(NSCORE)/libparserutils/COPYING
	$(Q)mkdir -p $(@D)
	$(Q)cp $< $@
LIBHUBBUB_SRC := src/charset/detect.c src/parser.c src/tokeniser/entities.c src/tokeniser/tokeniser.c src/treebuilder/after_after_body.c src/treebuilder/after_after_frameset.c src/treebuilder/after_body.c src/treebuilder/after_frameset.c src/treebuilder/after_head.c src/treebuilder/before_head.c src/treebuilder/before_html.c src/treebuilder/element-type.c src/treebuilder/generic_rcdata.c src/treebuilder/in_body.c src/treebuilder/in_caption.c src/treebuilder/in_cell.c src/treebuilder/in_column_group.c src/treebuilder/in_foreign_content.c src/treebuilder/in_frameset.c src/treebuilder/in_head.c src/treebuilder/in_head_noscript.c src/treebuilder/in_row.c src/treebuilder/in_select.c src/treebuilder/in_select_in_table.c src/treebuilder/in_table.c src/treebuilder/in_table_body.c src/treebuilder/initial.c src/treebuilder/treebuilder.c src/utils/errors.c src/utils/string.c
LIBHUBBUB_OBJ := $(addprefix $(BUILD)/browser/libhubbub/,$(LIBHUBBUB_SRC:.c=.o))
LIBHUBBUB_HDR := hubbub/errors.h hubbub/functypes.h hubbub/hubbub.h hubbub/parser.h hubbub/tree.h hubbub/types.h
SDK_FILES += $(SDK)/libhubbub.a $(SDK)/libhubbub-COPYING $(addprefix $(SDK)/include/,$(LIBHUBBUB_HDR))
$(BUILD)/browser/libhubbub/%.o: $(NSCORE)/libhubbub/%.c $(SDK)/include/.ready $(SDK)/include/iconv.h
	$(Q)mkdir -p $(@D)
	$(Q)$(CC) $(SDK_CFLAGS) -I$(NSCORE)/libwapcaplet/include -I$(NSCORE)/libnsbmp/include -I$(NSCORE)/libnsgif/include -I$(NSCORE)/libutf8proc/include -I$(NSCORE)/libutf8proc/include/libutf8proc -I$(NSCORE)/libparserutils/include -I$(NSCORE)/libhubbub/include -I$(NSCORE)/libcss/include -I$(NSCORE)/libdom/include -I$(NSCORE)/librosprite/include -I$(NSCORE)/libhubbub/src -I$(NSCORE)/libhubbub -I$(NSCORE)/libhubbub/bindings -D_DEFAULT_SOURCE -D_BSD_SOURCE -DUTF8PROC_STATIC -D_ALIGNED="__attribute__((aligned))" -DSTMTEXPR=1 -O2 -g0 -c -o $@ $<
$(SDK)/libhubbub.a: $(LIBHUBBUB_OBJ)
	$(Q)rm -f $@
	$(Q)$(AR) rcs $@ $^
$(addprefix $(SDK)/include/,$(LIBHUBBUB_HDR)): $(SDK)/include/%: $(NSCORE)/libhubbub/include/% $(SDK)/include/.ready
	$(Q)mkdir -p $(@D)
	$(Q)cp $< $@
$(SDK)/libhubbub-COPYING: $(NSCORE)/libhubbub/COPYING
	$(Q)mkdir -p $(@D)
	$(Q)cp $< $@
LIBCSS_SRC := src/charset/detect.c src/lex/lex.c src/parse/font_face.c src/parse/important.c src/parse/language.c src/parse/mq.c src/parse/parse.c src/parse/properties/autogenerated_align_content.c src/parse/properties/autogenerated_align_items.c src/parse/properties/autogenerated_align_self.c src/parse/properties/autogenerated_background_attachment.c src/parse/properties/autogenerated_background_color.c src/parse/properties/autogenerated_background_image.c src/parse/properties/autogenerated_background_repeat.c src/parse/properties/autogenerated_border_bottom.c src/parse/properties/autogenerated_border_bottom_color.c src/parse/properties/autogenerated_border_bottom_style.c src/parse/properties/autogenerated_border_bottom_width.c src/parse/properties/autogenerated_border_collapse.c src/parse/properties/autogenerated_border_left.c src/parse/properties/autogenerated_border_left_color.c src/parse/properties/autogenerated_border_left_style.c src/parse/properties/autogenerated_border_left_width.c src/parse/properties/autogenerated_border_right.c src/parse/properties/autogenerated_border_right_color.c src/parse/properties/autogenerated_border_right_style.c src/parse/properties/autogenerated_border_right_width.c src/parse/properties/autogenerated_border_side_color.c src/parse/properties/autogenerated_border_side_style.c src/parse/properties/autogenerated_border_side_width.c src/parse/properties/autogenerated_border_top.c src/parse/properties/autogenerated_border_top_color.c src/parse/properties/autogenerated_border_top_style.c src/parse/properties/autogenerated_border_top_width.c src/parse/properties/autogenerated_bottom.c src/parse/properties/autogenerated_box_sizing.c src/parse/properties/autogenerated_break_after.c src/parse/properties/autogenerated_break_before.c src/parse/properties/autogenerated_break_inside.c src/parse/properties/autogenerated_caption_side.c src/parse/properties/autogenerated_clear.c src/parse/properties/autogenerated_color.c src/parse/properties/autogenerated_column_count.c src/parse/properties/autogenerated_column_fill.c src/parse/properties/autogenerated_column_gap.c src/parse/properties/autogenerated_column_rule_color.c src/parse/properties/autogenerated_column_rule_style.c src/parse/properties/autogenerated_column_rule_width.c src/parse/properties/autogenerated_column_span.c src/parse/properties/autogenerated_column_width.c src/parse/properties/autogenerated_counter_increment.c src/parse/properties/autogenerated_counter_reset.c src/parse/properties/autogenerated_cue_after.c src/parse/properties/autogenerated_cue_before.c src/parse/properties/autogenerated_direction.c src/parse/properties/autogenerated_display.c src/parse/properties/autogenerated_empty_cells.c src/parse/properties/autogenerated_flex_basis.c src/parse/properties/autogenerated_flex_direction.c src/parse/properties/autogenerated_flex_grow.c src/parse/properties/autogenerated_flex_shrink.c src/parse/properties/autogenerated_flex_wrap.c src/parse/properties/autogenerated_float.c src/parse/properties/autogenerated_font_size.c src/parse/properties/autogenerated_font_style.c src/parse/properties/autogenerated_font_variant.c src/parse/properties/autogenerated_height.c src/parse/properties/autogenerated_justify_content.c src/parse/properties/autogenerated_left.c src/parse/properties/autogenerated_letter_spacing.c src/parse/properties/autogenerated_line_height.c src/parse/properties/autogenerated_list_style_image.c src/parse/properties/autogenerated_list_style_position.c src/parse/properties/autogenerated_margin_bottom.c src/parse/properties/autogenerated_margin_left.c src/parse/properties/autogenerated_margin_right.c src/parse/properties/autogenerated_margin_side.c src/parse/properties/autogenerated_margin_top.c src/parse/properties/autogenerated_max_height.c src/parse/properties/autogenerated_max_width.c src/parse/properties/autogenerated_min_height.c src/parse/properties/autogenerated_min_width.c src/parse/properties/autogenerated_order.c src/parse/properties/autogenerated_orphans.c src/parse/properties/autogenerated_outline_color.c src/parse/properties/autogenerated_outline_style.c src/parse/properties/autogenerated_outline_width.c src/parse/properties/autogenerated_overflow_x.c src/parse/properties/autogenerated_overflow_y.c src/parse/properties/autogenerated_padding_bottom.c src/parse/properties/autogenerated_padding_left.c src/parse/properties/autogenerated_padding_right.c src/parse/properties/autogenerated_padding_side.c src/parse/properties/autogenerated_padding_top.c src/parse/properties/autogenerated_page_break_after.c src/parse/properties/autogenerated_page_break_before.c src/parse/properties/autogenerated_page_break_inside.c src/parse/properties/autogenerated_pause_after.c src/parse/properties/autogenerated_pause_before.c src/parse/properties/autogenerated_pitch.c src/parse/properties/autogenerated_pitch_range.c src/parse/properties/autogenerated_position.c src/parse/properties/autogenerated_richness.c src/parse/properties/autogenerated_right.c src/parse/properties/autogenerated_side.c src/parse/properties/autogenerated_speak.c src/parse/properties/autogenerated_speak_header.c src/parse/properties/autogenerated_speak_numeral.c src/parse/properties/autogenerated_speak_punctuation.c src/parse/properties/autogenerated_speech_rate.c src/parse/properties/autogenerated_stress.c src/parse/properties/autogenerated_table_layout.c src/parse/properties/autogenerated_text_align.c src/parse/properties/autogenerated_text_indent.c src/parse/properties/autogenerated_text_transform.c src/parse/properties/autogenerated_top.c src/parse/properties/autogenerated_unicode_bidi.c src/parse/properties/autogenerated_vertical_align.c src/parse/properties/autogenerated_visibility.c src/parse/properties/autogenerated_volume.c src/parse/properties/autogenerated_white_space.c src/parse/properties/autogenerated_widows.c src/parse/properties/autogenerated_width.c src/parse/properties/autogenerated_word_spacing.c src/parse/properties/autogenerated_writing_mode.c src/parse/properties/autogenerated_z_index.c src/parse/properties/azimuth.c src/parse/properties/background.c src/parse/properties/background_position.c src/parse/properties/border.c src/parse/properties/border_color.c src/parse/properties/border_spacing.c src/parse/properties/border_style.c src/parse/properties/border_width.c src/parse/properties/clip.c src/parse/properties/column_rule.c src/parse/properties/columns.c src/parse/properties/content.c src/parse/properties/cue.c src/parse/properties/cursor.c src/parse/properties/elevation.c src/parse/properties/fill_opacity.c src/parse/properties/flex.c src/parse/properties/flex_flow.c src/parse/properties/font.c src/parse/properties/font_family.c src/parse/properties/font_weight.c src/parse/properties/list_style.c src/parse/properties/list_style_type.c src/parse/properties/margin.c src/parse/properties/opacity.c src/parse/properties/outline.c src/parse/properties/overflow.c src/parse/properties/padding.c src/parse/properties/pause.c src/parse/properties/play_during.c src/parse/properties/properties.c src/parse/properties/quotes.c src/parse/properties/stroke_opacity.c src/parse/properties/text_decoration.c src/parse/properties/utils.c src/parse/properties/voice_family.c src/parse/propstrings.c src/select/arena.c src/select/computed.c src/select/dispatch.c src/select/font_face.c src/select/format_list_style.c src/select/hash.c src/select/properties/align_content.c src/select/properties/align_items.c src/select/properties/align_self.c src/select/properties/azimuth.c src/select/properties/background_attachment.c src/select/properties/background_color.c src/select/properties/background_image.c src/select/properties/background_position.c src/select/properties/background_repeat.c src/select/properties/border_bottom_color.c src/select/properties/border_bottom_style.c src/select/properties/border_bottom_width.c src/select/properties/border_collapse.c src/select/properties/border_left_color.c src/select/properties/border_left_style.c src/select/properties/border_left_width.c src/select/properties/border_right_color.c src/select/properties/border_right_style.c src/select/properties/border_right_width.c src/select/properties/border_spacing.c src/select/properties/border_top_color.c src/select/properties/border_top_style.c src/select/properties/border_top_width.c src/select/properties/bottom.c src/select/properties/box_sizing.c src/select/properties/break_after.c src/select/properties/break_before.c src/select/properties/break_inside.c src/select/properties/caption_side.c src/select/properties/clear.c src/select/properties/clip.c src/select/properties/color.c src/select/properties/column_count.c src/select/properties/column_fill.c src/select/properties/column_gap.c src/select/properties/column_rule_color.c src/select/properties/column_rule_style.c src/select/properties/column_rule_width.c src/select/properties/column_span.c src/select/properties/column_width.c src/select/properties/content.c src/select/properties/counter_increment.c src/select/properties/counter_reset.c src/select/properties/cue_after.c src/select/properties/cue_before.c src/select/properties/cursor.c src/select/properties/direction.c src/select/properties/display.c src/select/properties/elevation.c src/select/properties/empty_cells.c src/select/properties/fill_opacity.c src/select/properties/flex_basis.c src/select/properties/flex_direction.c src/select/properties/flex_grow.c src/select/properties/flex_shrink.c src/select/properties/flex_wrap.c src/select/properties/float.c src/select/properties/font_family.c src/select/properties/font_size.c src/select/properties/font_style.c src/select/properties/font_variant.c src/select/properties/font_weight.c src/select/properties/height.c src/select/properties/helpers.c src/select/properties/justify_content.c src/select/properties/left.c src/select/properties/letter_spacing.c src/select/properties/line_height.c src/select/properties/list_style_image.c src/select/properties/list_style_position.c src/select/properties/list_style_type.c src/select/properties/margin_bottom.c src/select/properties/margin_left.c src/select/properties/margin_right.c src/select/properties/margin_top.c src/select/properties/max_height.c src/select/properties/max_width.c src/select/properties/min_height.c src/select/properties/min_width.c src/select/properties/opacity.c src/select/properties/order.c src/select/properties/orphans.c src/select/properties/outline_color.c src/select/properties/outline_style.c src/select/properties/outline_width.c src/select/properties/overflow_x.c src/select/properties/overflow_y.c src/select/properties/padding_bottom.c src/select/properties/padding_left.c src/select/properties/padding_right.c src/select/properties/padding_top.c src/select/properties/page_break_after.c src/select/properties/page_break_before.c src/select/properties/page_break_inside.c src/select/properties/pause_after.c src/select/properties/pause_before.c src/select/properties/pitch.c src/select/properties/pitch_range.c src/select/properties/play_during.c src/select/properties/position.c src/select/properties/quotes.c src/select/properties/richness.c src/select/properties/right.c src/select/properties/speak.c src/select/properties/speak_header.c src/select/properties/speak_numeral.c src/select/properties/speak_punctuation.c src/select/properties/speech_rate.c src/select/properties/stress.c src/select/properties/stroke_opacity.c src/select/properties/table_layout.c src/select/properties/text_align.c src/select/properties/text_decoration.c src/select/properties/text_indent.c src/select/properties/text_transform.c src/select/properties/top.c src/select/properties/unicode_bidi.c src/select/properties/vertical_align.c src/select/properties/visibility.c src/select/properties/voice_family.c src/select/properties/volume.c src/select/properties/white_space.c src/select/properties/widows.c src/select/properties/width.c src/select/properties/word_spacing.c src/select/properties/writing_mode.c src/select/properties/z_index.c src/select/select.c src/select/strings.c src/select/unit.c src/stylesheet.c src/utils/errors.c src/utils/utils.c
LIBCSS_OBJ := $(addprefix $(BUILD)/browser/libcss/,$(LIBCSS_SRC:.c=.o))
LIBCSS_HDR := libcss/computed.h libcss/errors.h libcss/font_face.h libcss/fpmath.h libcss/functypes.h libcss/hint.h libcss/libcss.h libcss/properties.h libcss/select.h libcss/stylesheet.h libcss/types.h libcss/unit.h
SDK_FILES += $(SDK)/libcss.a $(SDK)/libcss-COPYING $(addprefix $(SDK)/include/,$(LIBCSS_HDR))
$(BUILD)/browser/libcss/%.o: $(NSCORE)/libcss/%.c $(SDK)/include/.ready $(SDK)/include/iconv.h
	$(Q)mkdir -p $(@D)
	$(Q)$(CC) $(SDK_CFLAGS) -I$(NSCORE)/libwapcaplet/include -I$(NSCORE)/libnsbmp/include -I$(NSCORE)/libnsgif/include -I$(NSCORE)/libutf8proc/include -I$(NSCORE)/libutf8proc/include/libutf8proc -I$(NSCORE)/libparserutils/include -I$(NSCORE)/libhubbub/include -I$(NSCORE)/libcss/include -I$(NSCORE)/libdom/include -I$(NSCORE)/librosprite/include -I$(NSCORE)/libcss/src -I$(NSCORE)/libcss -I$(NSCORE)/libcss/bindings -D_DEFAULT_SOURCE -D_BSD_SOURCE -DUTF8PROC_STATIC -D_ALIGNED="__attribute__((aligned))" -DSTMTEXPR=1 -O2 -g0 -c -o $@ $<
$(SDK)/libcss.a: $(LIBCSS_OBJ)
	$(Q)rm -f $@
	$(Q)$(AR) rcs $@ $^
$(addprefix $(SDK)/include/,$(LIBCSS_HDR)): $(SDK)/include/%: $(NSCORE)/libcss/include/% $(SDK)/include/.ready
	$(Q)mkdir -p $(@D)
	$(Q)cp $< $@
$(SDK)/libcss-COPYING: $(NSCORE)/libcss/COPYING
	$(Q)mkdir -p $(@D)
	$(Q)cp $< $@
LIBDOM_SRC := src/core/attr.c src/core/cdatasection.c src/core/characterdata.c src/core/comment.c src/core/doc_fragment.c src/core/document.c src/core/document_type.c src/core/element.c src/core/entity_ref.c src/core/implementation.c src/core/namednodemap.c src/core/node.c src/core/nodelist.c src/core/pi.c src/core/string.c src/core/text.c src/core/tokenlist.c src/core/typeinfo.c src/events/custom_event.c src/events/dispatch.c src/events/document_event.c src/events/event.c src/events/event_listener.c src/events/event_target.c src/events/keyboard_event.c src/events/mouse_event.c src/events/mouse_multi_wheel_event.c src/events/mouse_wheel_event.c src/events/mutation_event.c src/events/mutation_name_event.c src/events/text_event.c src/events/ui_event.c src/html/html_anchor_element.c src/html/html_applet_element.c src/html/html_area_element.c src/html/html_base_element.c src/html/html_basefont_element.c src/html/html_body_element.c src/html/html_br_element.c src/html/html_button_element.c src/html/html_canvas_element.c src/html/html_collection.c src/html/html_directory_element.c src/html/html_div_element.c src/html/html_dlist_element.c src/html/html_document.c src/html/html_element.c src/html/html_fieldset_element.c src/html/html_font_element.c src/html/html_form_element.c src/html/html_frame_element.c src/html/html_frameset_element.c src/html/html_head_element.c src/html/html_heading_element.c src/html/html_hr_element.c src/html/html_html_element.c src/html/html_iframe_element.c src/html/html_image_element.c src/html/html_input_element.c src/html/html_isindex_element.c src/html/html_label_element.c src/html/html_legend_element.c src/html/html_li_element.c src/html/html_link_element.c src/html/html_map_element.c src/html/html_menu_element.c src/html/html_meta_element.c src/html/html_mod_element.c src/html/html_object_element.c src/html/html_olist_element.c src/html/html_opt_group_element.c src/html/html_option_element.c src/html/html_options_collection.c src/html/html_paragraph_element.c src/html/html_param_element.c src/html/html_pre_element.c src/html/html_quote_element.c src/html/html_script_element.c src/html/html_select_element.c src/html/html_style_element.c src/html/html_table_element.c src/html/html_tablecaption_element.c src/html/html_tablecell_element.c src/html/html_tablecol_element.c src/html/html_tablerow_element.c src/html/html_tablesection_element.c src/html/html_text_area_element.c src/html/html_title_element.c src/html/html_ulist_element.c src/utils/character_valid.c src/utils/hashtable.c src/utils/namespace.c src/utils/validate.c src/utils/walk.c bindings/hubbub/parser.c
LIBDOM_OBJ := $(addprefix $(BUILD)/browser/libdom/,$(LIBDOM_SRC:.c=.o))
LIBDOM_HDR := dom/core/attr.h dom/core/cdatasection.h dom/core/characterdata.h dom/core/comment.h dom/core/doc_fragment.h dom/core/document.h dom/core/document_type.h dom/core/element.h dom/core/entity_ref.h dom/core/exceptions.h dom/core/implementation.h dom/core/namednodemap.h dom/core/node.h dom/core/nodelist.h dom/core/pi.h dom/core/string.h dom/core/text.h dom/core/tokenlist.h dom/core/typeinfo.h dom/dom.h dom/events/custom_event.h dom/events/document_event.h dom/events/event.h dom/events/event_listener.h dom/events/event_target.h dom/events/events.h dom/events/keyboard_event.h dom/events/mouse_event.h dom/events/mouse_multi_wheel_event.h dom/events/mouse_wheel_event.h dom/events/mutation_event.h dom/events/mutation_name_event.h dom/events/text_event.h dom/events/ui_event.h dom/functypes.h dom/html/html_anchor_element.h dom/html/html_applet_element.h dom/html/html_area_element.h dom/html/html_base_element.h dom/html/html_basefont_element.h dom/html/html_body_element.h dom/html/html_br_element.h dom/html/html_button_element.h dom/html/html_canvas_element.h dom/html/html_collection.h dom/html/html_directory_element.h dom/html/html_div_element.h dom/html/html_dlist_element.h dom/html/html_document.h dom/html/html_element.h dom/html/html_elements.h dom/html/html_fieldset_element.h dom/html/html_font_element.h dom/html/html_form_element.h dom/html/html_frame_element.h dom/html/html_frameset_element.h dom/html/html_head_element.h dom/html/html_heading_element.h dom/html/html_hr_element.h dom/html/html_html_element.h dom/html/html_iframe_element.h dom/html/html_image_element.h dom/html/html_input_element.h dom/html/html_isindex_element.h dom/html/html_label_element.h dom/html/html_legend_element.h dom/html/html_li_element.h dom/html/html_link_element.h dom/html/html_map_element.h dom/html/html_menu_element.h dom/html/html_meta_element.h dom/html/html_mod_element.h dom/html/html_object_element.h dom/html/html_olist_element.h dom/html/html_opt_group_element.h dom/html/html_option_element.h dom/html/html_options_collection.h dom/html/html_paragraph_element.h dom/html/html_param_element.h dom/html/html_pre_element.h dom/html/html_quote_element.h dom/html/html_script_element.h dom/html/html_select_element.h dom/html/html_style_element.h dom/html/html_table_element.h dom/html/html_tablecaption_element.h dom/html/html_tablecell_element.h dom/html/html_tablecol_element.h dom/html/html_tablerow_element.h dom/html/html_tablesection_element.h dom/html/html_text_area_element.h dom/html/html_title_element.h dom/html/html_ulist_element.h dom/inttypes.h dom/walk.h
SDK_FILES += $(SDK)/libdom.a $(SDK)/libdom-COPYING $(addprefix $(SDK)/include/,$(LIBDOM_HDR))
$(BUILD)/browser/libdom/%.o: $(NSCORE)/libdom/%.c $(SDK)/include/.ready $(SDK)/include/iconv.h
	$(Q)mkdir -p $(@D)
	$(Q)$(CC) $(SDK_CFLAGS) -I$(NSCORE)/libwapcaplet/include -I$(NSCORE)/libnsbmp/include -I$(NSCORE)/libnsgif/include -I$(NSCORE)/libutf8proc/include -I$(NSCORE)/libutf8proc/include/libutf8proc -I$(NSCORE)/libparserutils/include -I$(NSCORE)/libhubbub/include -I$(NSCORE)/libcss/include -I$(NSCORE)/libdom/include -I$(NSCORE)/librosprite/include -I$(NSCORE)/libdom/src -I$(NSCORE)/libdom -I$(NSCORE)/libdom/bindings -D_DEFAULT_SOURCE -D_BSD_SOURCE -DUTF8PROC_STATIC -D_ALIGNED="__attribute__((aligned))" -DSTMTEXPR=1 -O2 -g0 -c -o $@ $<
$(SDK)/libdom.a: $(LIBDOM_OBJ)
	$(Q)rm -f $@
	$(Q)$(AR) rcs $@ $^
$(addprefix $(SDK)/include/,$(LIBDOM_HDR)): $(SDK)/include/%: $(NSCORE)/libdom/include/% $(SDK)/include/.ready
	$(Q)mkdir -p $(@D)
	$(Q)cp $< $@
$(SDK)/libdom-COPYING: $(NSCORE)/libdom/COPYING
	$(Q)mkdir -p $(@D)
	$(Q)cp $< $@
LIBROSPRITE_SRC := src/librosprite.c src/palette2c.c
LIBROSPRITE_OBJ := $(addprefix $(BUILD)/browser/librosprite/,$(LIBROSPRITE_SRC:.c=.o))
LIBROSPRITE_HDR := librosprite.h
SDK_FILES += $(SDK)/librosprite.a $(SDK)/librosprite-COPYING $(addprefix $(SDK)/include/,$(LIBROSPRITE_HDR))
$(BUILD)/browser/librosprite/%.o: $(NSCORE)/librosprite/%.c $(SDK)/include/.ready $(SDK)/include/iconv.h
	$(Q)mkdir -p $(@D)
	$(Q)$(CC) $(SDK_CFLAGS) -I$(NSCORE)/libwapcaplet/include -I$(NSCORE)/libnsbmp/include -I$(NSCORE)/libnsgif/include -I$(NSCORE)/libutf8proc/include -I$(NSCORE)/libutf8proc/include/libutf8proc -I$(NSCORE)/libparserutils/include -I$(NSCORE)/libhubbub/include -I$(NSCORE)/libcss/include -I$(NSCORE)/libdom/include -I$(NSCORE)/librosprite/include -I$(NSCORE)/librosprite/src -I$(NSCORE)/librosprite -I$(NSCORE)/librosprite/bindings -D_DEFAULT_SOURCE -D_BSD_SOURCE -DUTF8PROC_STATIC -D_ALIGNED="__attribute__((aligned))" -DSTMTEXPR=1 -O2 -g0 -c -o $@ $<
$(SDK)/librosprite.a: $(LIBROSPRITE_OBJ)
	$(Q)rm -f $@
	$(Q)$(AR) rcs $@ $^
$(addprefix $(SDK)/include/,$(LIBROSPRITE_HDR)): $(SDK)/include/%: $(NSCORE)/librosprite/include/% $(SDK)/include/.ready
	$(Q)mkdir -p $(@D)
	$(Q)cp $< $@
$(SDK)/librosprite-COPYING: $(NSCORE)/librosprite/COPYING
	$(Q)mkdir -p $(@D)
	$(Q)cp $< $@
NSCORE_TEST_LIBS := $(addprefix $(SDK)/,libdom.a libhubbub.a libcss.a libparserutils.a libwapcaplet.a libiconv.a libutf8proc.a)
$(BUILD)/browser/nscoretest.o: usr/bin/nscoretest.c $(SDK)/include/.ready $(SDK)/include/iconv.h
	$(Q)mkdir -p $(@D)
	$(Q)$(CC) $(SDK_CFLAGS) $(foreach l,libdom libhubbub libcss libparserutils libwapcaplet libutf8proc,-I$(NSCORE)/$(l)/include) -I$(NSCORE)/libdom -O2 -c -o $@ $<
$(BUILD)/bin/nscoretest: $(BUILD)/browser/nscoretest.o $(NSCORE_TEST_LIBS) $(SDK)/libc.a $(SDK)/libm.a $(SDK)/crt0.o $(SDK)/user.ld
	$(Q)mkdir -p $(@D)
	$(Q)$(SMALL_LINK) -s --gc-sections -T $(SDK)/user.ld -o $@ $(SDK)/crt0.o $< --start-group $(NSCORE_TEST_LIBS) $(SDK)/libm.a $(SDK)/libc.a --end-group
NSDOM_BIND_HDR := $(addprefix $(SDK)/include/dom/bindings/hubbub/,parser.h errors.h)
SDK_FILES += $(NSDOM_BIND_HDR)
$(NSDOM_BIND_HDR): $(SDK)/include/dom/bindings/hubbub/%: $(NSCORE)/libdom/bindings/hubbub/% $(SDK)/include/.ready
	$(Q)mkdir -p $(@D)
	$(Q)cp $< $@
SDK_FILES += $(SDK)/libnspsl.a $(SDK)/include/nspsl.h $(SDK)/libnspsl-COPYING
$(BUILD)/browser/libnspsl/nspsl.o: $(NSCORE)/libnspsl/src/nspsl.c $(NSCORE)/libnspsl/src/psl.inc $(SDK)/include/.ready
	$(Q)mkdir -p $(@D)
	$(Q)$(CC) $(SDK_CFLAGS) -I$(NSCORE)/libnspsl/include -O2 -g0 -c -o $@ $<
$(SDK)/libnspsl.a: $(BUILD)/browser/libnspsl/nspsl.o
	$(Q)$(AR) rcs $@ $^
$(SDK)/include/nspsl.h: $(NSCORE)/libnspsl/include/nspsl.h $(SDK)/include/.ready
	$(Q)cp $< $@
$(SDK)/libnspsl-COPYING: $(NSCORE)/libnspsl/COPYING
	$(Q)cp $< $@

LIBNSUTILS := $(NSCORE)/libnsutils
LIBNSUTILS_OBJ := $(addprefix $(BUILD)/browser/libnsutils/,base64.o time.o unistd.o)
LIBNSUTILS_HDR := $(patsubst $(LIBNSUTILS)/include/%,$(SDK)/include/%,$(wildcard $(LIBNSUTILS)/include/nsutils/*.h))
SDK_FILES += $(SDK)/libnsutils.a $(SDK)/libnsutils-COPYING $(LIBNSUTILS_HDR)
$(BUILD)/browser/libnsutils/%.o: $(LIBNSUTILS)/src/%.c $(SDK)/include/.ready
	$(Q)mkdir -p $(@D)
	$(Q)$(CC) $(SDK_CFLAGS) -I$(LIBNSUTILS)/include -D__project9__ -O2 -g0 -c -o $@ $<
$(SDK)/libnsutils.a: $(LIBNSUTILS_OBJ)
	$(Q)rm -f $@
	$(Q)$(AR) rcs $@ $^
$(LIBNSUTILS_HDR): $(SDK)/include/%: $(LIBNSUTILS)/include/% $(SDK)/include/.ready
	$(Q)mkdir -p $(@D)
	$(Q)cp $< $@
$(SDK)/libnsutils-COPYING: $(LIBNSUTILS)/COPYING
	$(Q)mkdir -p $(@D)
	$(Q)cp $< $@
