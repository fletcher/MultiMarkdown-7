/**

	libMultiMarkdown7 -- Lightweight markup processor to produce HTML, LaTeX, and more.

	@file docx.c

	@brief


	@author	Fletcher T. Penney
	@bug

**/

/*

	MIT License

	Copyright (c) 2024-2026 Fletcher T. Penney

	Permission is hereby granted, free of charge, to any person obtaining a copy
	of this software and associated documentation files (the "Software"), to deal
	in the Software without restriction, including without limitation the rights
	to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
	copies of the Software, and to permit persons to whom the Software is
	furnished to do so, subject to the following conditions:

	The above copyright notice and this permission notice shall be included in all
	copies or substantial portions of the Software.

	THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
	IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
	FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
	AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
	LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
	OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
	SOFTWARE.

*/


#include <stdio.h>
#include <stdlib.h>

#include "mmd_node.h"
#include "text_buffer.h"
#include "read_ctx.h"
#include "write_ctx.h"
#include "mmd_utilities.h"
#include "mmd_scanner.h"
#include "mmd_token_scanner.h"
#include "char.h"

#include "export_core.h"
#include "assets.h"
#include "docx.h"
#include "html.h"
#include "zip.h"

#if (defined(__WIN32) || defined(__WIN32__) || defined(_MSC_VER))
#else
	#include <libgen.h>
#endif


#define F(i,n) for(int i= 0;i<n;i++)
#define Fs(i,n) for(size_t i= 0;i<n;i++)


static void export_docx_tokens(mmd_node * t, const char * text, size_t len, text_buffer * out, read_ctx * r, write_ctx * w, uint32_t options);
static void export_docx_blocks(mmd_node * b, const char * text, text_buffer * out, read_ctx * r, write_ctx * w, uint32_t options);


typedef struct {
	char			padding;

	int 			check_run;
	int 			check_text;

	const char *	prefix;
	int 			pre_descent_padding;
	int				descent;
	int 			pad_post_descent;
	const char *	suffix;
	int				post_suffix_padding;
	int				skip;

	// The following are calculated with precalculate_rules(), so do not need to be included manually in the code
	int 			prefix_len;
	int				suffix_len;
} docx_parse_rule;

static docx_parse_rule rules[256] = {
	[BLOCK_CODE_INDENTED]			= { 2, 0, 0, "<w:p>", 0, DESCEND_LINES_RAW, 0, "</w:p>", 0, 0, 0, 0 },
	[BLOCK_DEFLIST]					= { 0, 0, 0, NULL, 0, DESCEND_CHILD, 0, NULL, 0, 0, 0, 0 },
	[BLOCK_TERM]					= { 2, 0, 0, "<w:p>", 0, DESCEND_CONTENT, 0, "</w:p>", 0, 0, 0, 0 },
	[BLOCK_HR]						= { 2, 0, 0, "<w:p>", 0, 0, 0, "</w:p>", 0, 0, 0, 0 },
	[BLOCK_PARA]					= { 2, 0, 0, "<w:p>", 0, DESCEND_CONTENT, 0, "</w:p>", 0, 0, 0, 0 },

	[BLOCK_TABLE]					= { 2, 0, 0, "<w:tbl><w:tblPr><w:tblStyle w:val=\"MMDTable\"/></w:tblPr><w:tblGrid>", 0, DESCEND_CHILD, 0, "</w:tbl>", 0, 0, 0, 0 },
	[BLOCK_TABLE_HEADER]			= { 0, 0, 0, NULL, 0, DESCEND_CHILD, 0, NULL, 0, 0, 0, 0 },
	[BLOCK_TABLE_SECTION]			= { 0, 0, 0, NULL, 0, DESCEND_CHILD, 0, NULL, 0, 0, 0, 0 },
	[BLOCK_TABLE_ROW]				= { 1, 0, 0, "<w:tr>", 0, NONE, 0, "</w:tr>", 0, 0, 0, 0 },

	[TOKEN_ANGLE_LEFT]				= { 0, 1, 1, "&lt;", 0, NONE, 0, NULL, 0, 0, 0, 0 },
	[TOKEN_ANGLE_RIGHT]				= { 0, 1, 1, "&gt;", 0, NONE, 0, NULL, 0, 0, 0, 0 },
	[TOKEN_APOSTROPHE]				= { 0, 1, 1, "&#8217;", 0, NONE, 0, NULL, 0, 0, 0, 0 },
	[TOKEN_DASH_M]					= { 0, 1, 1, "&#8212;", 0, NONE, 0, NULL, 0, 0, 0, 0 },
	[TOKEN_DASH_N]					= { 0, 1, 1, "&#8211;", 0, NONE, 0, NULL, 0, 0, 0, 0 },
	[TOKEN_ELLIPSIS]				= { 0, 1, 1, "&#8230;", 0, NONE, 0, NULL, 0, 0, 0, 0 },
	[TOKEN_AMPERSAND]				= { 0, 1, 1, "&amp;", 0, NONE, 0, NULL, 0, 0, 0, 0 },
	[TOKEN_AMPERSAND_LONG]			= { 0, 1, 1, "&amp;", 0, NONE, 0, NULL, 0, 0, 0, 0 },
	[TOKEN_NBSP]					= { 0, 1, 1, "&#160;", 0, NONE, 0, NULL, 0, 0, 0, 0 },
	[TOKEN_QUOTE_DOUBLE]			= { 0, 1, 1, "&quot;", 0, NONE, 0, NULL, 0, 0, 0, 0 },

	[TOKEN_PAIR_PAREN]				= { 0, 1, 1, "(", 0, DESCEND_CHILD, 0, NULL, 0, 0, 0, 0 },
	[TOKEN_PAIR_BRACE]				= { 0, 1, 1, "{", 0, DESCEND_CHILD, 0, NULL, 0, 0, 0, 0 },

	[TOKEN_PAIR_STAR_USED]			= { 0, 0, 0, NULL, 0, DESCEND_CHILD, 0, NULL, 0, 1, 0, 0 },
	[TOKEN_PAIR_UL_USED]			= { 0, 0, 0, NULL, 0, DESCEND_CHILD, 0, NULL, 0, 1, 0, 0 },

	[TOKEN_ESCAPED_CHARACTER]		= { 0, 1, 1, NULL, 0, NONE, 0, NULL, 0, 0, 0, 0 },
	[TOKEN_TEXT]					= { 2, 1, 1, NULL, 0, 0, 0, NULL, 0, 0, 0, 0 },
	[TOKEN_TEXT_WHITESPACE]			= { 0, 1, 1, " ", 0, NONE, 0, NULL, 0, 0, 0, 0 },
};


static smart_quote single_quotes[16] = {
	[QUOTES_ENGLISH]			= { "&#8216;", "&#8217;", 0, 0 },
	[QUOTES_DUTCH]				= { "&#8216;", "&#8217;", 0, 0 },
	[QUOTES_SWEDISH]			= { "&#8217;", "&#8217;", 0, 0 },
	[QUOTES_FRENCH]				= { "&#39;", "&#8217;", 0, 0 },
	[QUOTES_GERMAN]				= { "&#8218;", "&#8216;", 0, 0 },
	[QUOTES_GERMAN_GUILLEMETS]	= { "&#8250;", "&#8249;", 0, 0 },
	[QUOTES_SPANISH]			= { "&#8216;", "&#8217;", 0, 0 },
};


static smart_quote double_quotes[16] = {
	[QUOTES_ENGLISH]			= { "&#8220;", "&#8221;", 0, 0 },
	[QUOTES_DUTCH]				= { "&#8222;", "&#8221;", 0, 0 },
	[QUOTES_SWEDISH]			= { "&#8221;", "&#8221;", 0, 0 },
	[QUOTES_FRENCH]				= { "&#171;", "&#187;", 0, 0 },
	[QUOTES_GERMAN]				= { "&#8222;", "&#8220;", 0, 0 },
	[QUOTES_GERMAN_GUILLEMETS]	= { "&#187;", "&#171;", 0, 0 },
	[QUOTES_SPANISH]			= { "&#171;", "&#187;", 0, 0 },
};


static const struct {
	const char *	id;
	int				size;
	int				before;
	int				after;
	bool			bold;
	bool			italic;
} headers[] = {
	// Sizes in points
	{ "Heading1", 22, 18, 8, true, false },
	{ "Heading2", 18, 16, 6, true, false },
	{ "Heading3", 15, 14, 6, true, false },
	{ "Heading4", 13, 12, 4, true, false },
	{ "Heading5", 12, 10, 4, true, false },
	{ "Heading6", 11,  8, 4, true, true  }
};



/// Open a new <w:r> if needed
static void check_run(text_buffer * out, write_ctx * w) {
	if (w->in_run) {
		return;
	}

	mmd_print_const(out, "<w:r>");

	if (w->run_attributes) {
		mmd_print_const(out, "<w:rPr>");

		if (w->run_attributes & ATTR_CODE) {
			mmd_print_const(out, "<w:rStyle w:val=\"Code\"/>");
		} else if (w->run_attributes & ATTR_LINK) {
			mmd_print_const(out, "<w:rStyle w:val=\"Hyperlink\"/>");
		}

		if (w->run_attributes & ATTR_STRONG) {
			mmd_print_const(out, "<w:b/>");
		}

		if (w->run_attributes & ATTR_EMPH) {
			mmd_print_const(out, "<w:i/>");
		}

		if (w->run_attributes & ATTR_SUPER) {
			mmd_print_const(out, "<w:vertAlign w:val=\"superscript\"/>");
		}

		if (w->run_attributes & ATTR_SUB) {
			mmd_print_const(out, "<w:vertAlign w:val=\"subscript\"/>");
		}

		mmd_print_const(out, "</w:rPr>");
	}

	w->in_run = true;
}


// Open a new <w:t> if needed
static void check_text(text_buffer * out, write_ctx * w) {
	if (w->in_text) {
		return;
	}

	check_run(out, w);

	mmd_print_const(out, "<w:t xml:space=\"preserve\">");
	w->in_text = true;
}


// Close <w:t> if one is open
static void close_text(text_buffer * out, write_ctx * w) {
	if (w->in_text) {
		mmd_print_const(out, "</w:t>");
		w->in_text = false;
	}
}

/// Close <w:r> if one is open
static void close_run(text_buffer * out, write_ctx * w) {
	close_text(out, w);

	if (w->in_run) {
		mmd_print_const(out, "</w:r>");
		w->in_run = false;
	}
}


/// Consolidate paragraph customization to handle indentation
static void add_paragraph_properties(text_buffer * out, write_ctx * w, const char * style) {
	int bq_depth = w->blockquote_depth;
	bool quote = !style && bq_depth > 0;

	if (!style && !quote && w->in_endnote) {
		style = "FootnoteText";
	}

	if (!style && !quote && !w->list_num_id && !w->in_list_item) {
		return;
	}

	mmd_print_const(out, "<w:pPr>");

	if (style || quote) {
		text_buffer_append_printf(out, "<w:pStyle w:val=\"%s\"/>", quote ? "BlockQuote" : style);
	}

	if (w->list_num_id) {
		mmd_print_const(out, "<w:numPr>");

		text_buffer_append_printf(out, "<w:ilvl w:val=\"%d\"/>", w->list_level);

		text_buffer_append_printf(out, "<w:numId w:val=\"%d\"/>", w->list_num_id);

		mmd_print_const(out, "</w:numPr>");
	}

	if (w->compact_after && w->list_num_id && !style) {
		mmd_print_const(out, "<w:spacing w:after=\"0\"/>");
	}

	bool indent_quote = bq_depth > 0 && (!quote || bq_depth > 1);
	bool indent_list = w->in_list_item && (!w->list_num_id || bq_depth > 0);

	if (indent_quote || indent_list) {
		int left = 360 * bq_depth;
		int right = left;

		if (w->in_list_item) {
			left += 720 * (w->list_level + 1);
		}

		if (style && (!strcmp(style, "CodeBlock") || !strcmp(style, "DefinitionDescription"))) {
			left += 360;
		}

		text_buffer_append_printf(out, "<w:ind w:left=\"%d\" w:right=\"%d\"/>", left, right);
	}

	mmd_print_const(out, "</w:pPr>");
}


/// Special characters
static void export_docx_raw_char(char c, text_buffer * out) {
	switch (c) {
		case '&':
			mmd_print_const(out, "&amp;");
			break;

		case '<':
			mmd_print_const(out, "&lt;");
			break;

		case '>':
			mmd_print_const(out, "&gt;");
			break;

		case '"':
			mmd_print_const(out, "&quot;");
			break;

		case '\r':
			break;

		default:
			text_buffer_append_c(out, c);
			break;
	}
}


static void export_docx_raw_text(const char * text, size_t len, text_buffer * out) {
	const char * stop = text + len;

	while (text < stop) {
		export_docx_raw_char(*text, out);

		text++;
	}
}


static void export_docx_numeric_entity(const char * s, size_t len, text_buffer * out) {
	bool hex = s[2] == 'x' || s[2] == 'X';
	const char * digits = s + (hex ? 3 : 2);
	char * end;
	unsigned long c = strtoul(digits, &end, hex ? 16 : 10);

	if (end == digits || end != s + len - 1) {
		export_docx_raw_text(s, len, out);
	} else if (c == 9 || c == 10 || c == 13 ||
			   (c >= 0x20 && c <= 0xD7FF) ||
			   (c >= 0xE000 && c <= 0xFFFD) ||
			   (c >= 0x10000 && c <= 0x10FFFF)) {
		if (s[2] == 'X') {
			mmd_print_const(out, "&#x");
			text_buffer_append_text(out, s + 3, len - 3);
		} else {
			text_buffer_append_text(out, s, len);
		}
	} else {
		mmd_print_const(out, "&#xFFFD;");
	}
}


static void export_docx_line_raw(mmd_line_node * l, const char * text, text_buffer * out, write_ctx * w, bool content_only) {
	if (l->general.type == LINE_EMPTY) {
		return;
	}

	text += l->general.start;
	size_t len = l->general.len;

	if (content_only) {
		text += l->c_start;
		len = l->c_len;
	}

	while (len && (text[len - 1] == '\n' || text[len - 1] == '\r')) {
		len--;
	}

	Fs(i, len) {
		if (text[i] == '\t') {
			check_run(out, w);
			close_text(out, w);
			mmd_print_const(out, "<w:tab/>");
		} else {
			check_text(out, w);
			export_docx_raw_char(text[i], out);
		}
	}
}


static void export_docx_lines_raw(mmd_line_node * l, const char * text, text_buffer * out, write_ctx * w, bool content_only) {
	bool first = true;

	while (l) {
		if (l->general.type != CODE_FENCE_LINE) {
			if (!first) {
				check_run(out, w);
				close_text(out, w);
				mmd_print_const(out, "<w:br/>");
			}

			first = false;

			export_docx_line_raw(l, text, out, w, content_only);
		}

		l = (mmd_line_node *) l->general.next;
	}
}


static int used_link_index(write_ctx * w, const char * url, size_t len) {
	stack * s = w->used_link_stack;

	// TODO: Need a faster search. Use hash?
	F(i, (int)s->size) {
		const char * target = stack_peek_index(s, i);

		if (strlen(target) == len && memcmp(target, url, len) == 0) {
			return i + 1;
		}
	}

	stack_push(s, my_strndup(url, len));

	return (int) s->size;
}


static int docx_anchor_id(read_ctx * r, const char * key) {
	Fs(i, r->header_stack->size) {
		header * h = stack_peek_index(r->header_stack, i);

		if (h && !strcmp(h->key, key)) {
			return (int)i + 1;
		}
	}

	return 0;
}


static void emit_docx_link(int idx, const link_def * l, const char * text, size_t len, mmd_node * n, text_buffer * out, read_ctx * r, write_ctx * w, uint32_t options) {
	enum run_attr prev = w->run_attributes;

	close_run(out, w);

	if (l && l->url[0] == '#') {
		text_buffer_append_printf(out, "<w:hyperlink w:anchor=\"MMDHeading%d\"", idx);
	} else {
		text_buffer_append_printf(out, "<w:hyperlink r:id=\"rIdLink%d\"", idx);
	}

	if (l && l->title_len) {
		mmd_print_const(out, " w:tooltip=\"");
		export_docx_raw_text(l->title, l->title_len, out);
		text_buffer_append_c(out, '"');
	}

	text_buffer_append_c(out, '>');

	w->run_attributes |= ATTR_LINK;

	if (n) {
		export_docx_tokens(n, text, len, out, r, w, options);
	} else {
		check_text(out, w);

		Fs(i, len) {
			export_docx_raw_char(text[i], out);

			if (text[i] == '&' && len - i >= 5 && !memcmp(text + i, "&amp;", 5)) {
				i += 4;
			}
		}
	}

	close_run(out, w);

	w->run_attributes = prev;

	mmd_print_const(out, "</w:hyperlink>");
}


static int export_docx_link_def(link_def * l, const char * text, size_t len, mmd_node * n, text_buffer * out, read_ctx * r, write_ctx * w, uint32_t options) {
	if (!l || !l->url_len || (w->run_attributes & ATTR_LINK)) {
		return 1;
	}

	bool internal = l->url[0] == '#';

	int idx = internal ? docx_anchor_id(r, &l->url[1])  : used_link_index(w, l->url, l->url_len);

	if (!idx) {
		return 1;
	}

	emit_docx_link(idx, l, text, len, n, out, r, w, options);

	return 0;
}


static void emit_docx_footnote_mark(text_buffer * out) {
	mmd_print_const(out, "<w:r><w:rPr><w:rStyle w:val=\"FootnoteReference\"/></w:rPr><w:footnoteRef/></w:r><w:r><w:t xml:space=\"preserve\"> </w:t></w:r>");
}


static int export_docx_endnote_def(unsigned char type, endnote_def * e, const char * text, size_t len, mmd_node * n, text_buffer * out, read_ctx * r, write_ctx * w, uint32_t options) {
	if (e && type == TOKEN_PAIR_BRACKET_CITATION) {
		if (!e->index) {
			stack_push(w->used_cite_stack, e);
			e->index = (int) w->used_cite_stack->size;
		}

		e->used = true;

		if (!e->not_cited) {
			check_text(out, w);

			mmd_print_const(out, "(");

			if (n && n->len) {
				export_docx_tokens(n, text, len, out, r, w, options);
				check_text(out, w);
				mmd_print_const(out, ", ");
			}

			text_buffer_append_printf(out, "%d)", e->index);
		}

		return 0;
	}

	if (!e || type != TOKEN_PAIR_BRACKET_FOOTNOTE) {
		return 1;
	}

	if (!e->index) {
		stack_push(w->used_note_stack, e);
		e->index = (int) w->used_note_stack->size;
	}

	close_run(out, w);

	if (e->used) {
		text_buffer_append_printf(out,
								  "<w:fldSimple w:instr=\" NOTEREF MMDFootnote%d \\f \\h \">"
								  "<w:r><w:rPr><w:rStyle w:val=\"FootnoteReference\"/></w:rPr>"
								  "<w:t>%d</w:t></w:r></w:fldSimple>", e->index, e->index);
	} else {
		size_t id = r->header_stack->size + e->index;

		text_buffer_append_printf(out,
								  "<w:bookmarkStart w:id=\"%zu\" w:name=\"MMDFootnote%d\"/>"
								  "<w:r><w:rPr><w:rStyle w:val=\"FootnoteReference\"/></w:rPr>"
								  "<w:footnoteReference w:id=\"%d\"/></w:r>"
								  "<w:bookmarkEnd w:id=\"%zu\"/>", id, e->index, e->index, id);
	}

	e->used = true;

	return 0;
}


static format_export fe = {
	.export_raw_text = export_docx_raw_text,
	.export_link_def = export_docx_link_def,
	.export_endnote_def = export_docx_endnote_def,
};


static void export_docx_token(mmd_node ** t, const char * text, size_t len, text_buffer * out, read_ctx * r, write_ctx * w, uint32_t options) {
	docx_parse_rule rule = rules[(*t)->type];

	if (rule.check_run) {
		check_run(out, w);
	}

	if (rule.check_text) {
		check_text(out, w);
	}

	switch ((*t)->type) {
		case TOKEN_ATX_MARKER:
		case TOKEN_BLOCKQUOTE_MARKER:
		case TOKEN_CITATION_MARKER:
		case TOKEN_DEFLIST_COLON:
		case TOKEN_GLOSSARY_MARKER:
		case TOKEN_LIST_MARKER:
		case TOKEN_FOOTNOTE_MARKER:
		case OBJECT_REPLACEMENT_CHARACTER:
		case CODE_FENCE_LINE:
		case TOKEN_EOF:
		case TOKEN_MANUAL_LABEL:
		case TOKEN_TABLE_DIVIDER:
			// Ignore these completely
			break;

		case TOKEN_ESCAPED_CHARACTER:
			export_docx_raw_char(text[(*t)->start + 1], out);
			break;

		case TOKEN_APOSTROPHE:
		case TOKEN_DASH_M:
		case TOKEN_DASH_N:
		case TOKEN_ELLIPSIS:
		case TOKEN_NBSP:
			if (options & MMD_OPTION_COMPATIBILITY) {
				text_buffer_append_text(out, &text[(*t)->start], (*t)->len);
			} else {
				text_buffer_append_text(out, rule.prefix, rule.prefix_len);
			}

			break;

		case TOKEN_PAIR_QUOTE_DOUBLE:
			check_text(out, w);

			if (options & MMD_OPTION_COMPATIBILITY) {
				mmd_print_const(out, "&quot;");
				export_docx_tokens((*t)->child, text, len, out, r, w, options);
				check_text(out, w);
				mmd_print_const(out, "&quot;");
			} else {
				text_buffer_append_text(out, double_quotes[(int)r->quotes_language].opener, double_quotes[(int)r->quotes_language].opener_len);
				export_docx_tokens((*t)->child, text, len, out, r, w, options);
				check_text(out, w);
				text_buffer_append_text(out, double_quotes[(int)r->quotes_language].closer, double_quotes[(int)r->quotes_language].closer_len);
			}

			(*t) = (*t)->next;
			break;

		case TOKEN_PAIR_QUOTE_SINGLE:
			check_text(out, w);


			if (options & MMD_OPTION_COMPATIBILITY) {
				text_buffer_append_c(out, '\'');
				export_docx_tokens((*t)->child, text, len, out, r, w, options);
				check_text(out, w);
				text_buffer_append_c(out, '\'');
			} else {
				text_buffer_append_text(out, single_quotes[(int)r->quotes_language].opener, single_quotes[(int)r->quotes_language].opener_len);
				export_docx_tokens((*t)->child, text, len, out, r, w, options);
				check_text(out, w);
				text_buffer_append_text(out, single_quotes[(int)r->quotes_language].closer, single_quotes[(int)r->quotes_language].closer_len);
			}

			(*t) = (*t)->next;
			break;

		case TOKEN_LINEBREAK:
			if ((*t)->next) {
				check_run(out, w);
				close_text(out, w);
				mmd_print_const(out, "<w:br/>");
			}

			break;

		case TOKEN_NL:
			if ((*t)->next) {
				check_text(out, w);
				text_buffer_append_c(out, ' ');
			}

			break;

		case TOKEN_HTML_ENTITY: {
			const char * s = &text[(*t)->start];
			size_t size = (*t)->len;

			check_text(out, w);

			if (size >= 4 && s[1] == '#') {
				export_docx_numeric_entity(s, size, out);
			} else if ((size == 4 && (!memcmp(s, "&lt;", 4) || !memcmp(s, "&gt;", 4))) ||
					   (size == 5 && !memcmp(s, "&amp;", 5)) ||
					   (size == 6 && (!memcmp(s, "&quot;", 6) || !memcmp(s, "&apos;", 6)))) {
				text_buffer_append_text(out, s, size);
			} else if (size == 6 && !memcmp(s, "&nbsp;", 6)) {
				mmd_print_const(out, "&#160;");
			} else {
				export_docx_raw_text(&text[(*t)->start], (*t)->len, out);
			}

			break;
		}

		case TOKEN_PAIR_STRONG:
		case TOKEN_PAIR_EMPH: {
			close_run(out, w);
			enum run_attr prev = w->run_attributes;

			w->run_attributes |= ((*t)->type == TOKEN_PAIR_STRONG) ? ATTR_STRONG : ATTR_EMPH;

			if ((*t)->child) {
				export_docx_tokens((*t)->child, text, len, out, r, w, options);
			}

			close_run(out, w);
			w->run_attributes = prev;

			(*t) = (*t)->next;
			break;
		}

		case TOKEN_PAIR_SUPERSCRIPT: {
			close_run(out, w);
			enum run_attr prev = w->run_attributes;

			w->run_attributes |= ATTR_SUPER;
			w->run_attributes &= ~ATTR_SUB;

			export_docx_tokens((*t)->child, text, len, out, r, w, options);

			close_run(out, w);
			w->run_attributes = prev;

			if ((*t)->next && (*t)->next->type == TOKEN_SUPERSCRIPT) {
				(*t) = (*t)->next;
			}

			break;
		}

		case TOKEN_PAIR_SUBSCRIPT: {
			close_run(out, w);
			enum run_attr prev = w->run_attributes;

			w->run_attributes |= ATTR_SUB;
			w->run_attributes &= ~ATTR_SUPER;

			export_docx_tokens((*t)->child, text, len, out, r, w, options);

			close_run(out, w);
			w->run_attributes = prev;

			if ((*t)->next && (*t)->next->type == TOKEN_SUBSCRIPT) {
				(*t) = (*t)->next;
			}

			break;
		}

		case TOKEN_PAIR_BACKTICK: {
			close_run(out, w);

			if (!(options & MMD_OPTION_COMPATIBILITY)) {
				if ((*t)->next && (*t)->next->next && ((*t)->next->next->type == TOKEN_PAIR_BRACE)) {
					mmd_node * n = (*t)->next->next;

					if (strncmp(&text[n->start], "{=", 2) == 0) {
						if (raw_filter_matches_format(&text[n->start], FORMAT_DOCX)) {
							// Raw text that should be included for DOCX format

							if ((*t)->child) {
								check_text(out, w);
								export_docx_raw_text(&text[(*t)->child->start], (*t)->child->tail->start + (*t)->child->tail->len - (*t)->child->start, out);
							}

						}

						(*t) = n->next;
						break;
					}
				}
			}

			enum run_attr prev = w->run_attributes;

			w->run_attributes |= ATTR_CODE;

			if ((*t)->child) {
				check_text(out, w);
				export_docx_raw_text(&text[(*t)->child->start], (*t)->child->tail->start + (*t)->child->tail->len - (*t)->child->start, out);
			}

			text_buffer_trim_trailing_whitespace(out);

			close_run(out, w);
			w->run_attributes = prev;

			(*t) = (*t)->next;

			break;
		}

		case TOKEN_PAIR_BRACKET_VARIABLE:
			check_text(out, w);

			if (export_token_pair(text, len, t, out, r, w, &fe, options)) {
				export_docx_raw_text(&text[(*t)->start], (*t)->next->start + (*t)->next->len - (*t)->start, out);
				(*t) = (*t)->next;
			}

			break;

		case TOKEN_PAIR_BRACKET_FOOTNOTE:
			if (w->in_endnote) {
				if (w->skip_endnote_label) {
					emit_docx_footnote_mark(out);
					w->skip_endnote_label = false;
				} else {
					check_text(out, w);
					export_docx_raw_text(&text[(*t)->start], (*t)->next->start + (*t)->next->len - (*t)->start, out);
				}

				(*t) = (*t)->next;
				break;
			}

		case TOKEN_PAIR_BRACKET_CITATION:
		case TOKEN_PAIR_BRACKET_NOT_CITED:
		case TOKEN_PAIR_BRACKET:
			if (export_token_pair(text, len, t, out, r, w, &fe, options)) {
				if ((*t)->type == TOKEN_PAIR_BRACKET_FOOTNOTE && (*t)->child) {
					(*t)->child->type = TOKEN_TEXT;
				}

				check_text(out, w);

				text_buffer_append_text(out, &text[(*t)->start], (int)(*t)->len);

				export_docx_tokens((*t)->child, text, len, out, r, w, options);
			}

			break;

		case TOKEN_PAIR_ANGLE: {
			size_t size = (*t)->next->start - (*t)->start - (*t)->len;

			if (size && (*t)->child && !(w->run_attributes & ATTR_LINK)) {
				const char * s = &text[(*t)->start + (*t)->len];
				bool url = scan_url(s) == size;

				if (url || scan_email(s) == size) {
					int idx;

					if (url || !strncmp(s, "mailto:", 7)) {
						idx = used_link_index(w, s, size);
					} else {
						char * target = malloc(size + 8);

						memcpy(target, "mailto:", 7);
						memcpy(target + 7, s, size);
						target[size + 7] = '\0';

						idx = used_link_index(w, target, size + 7);

						free(target);
					}

					emit_docx_link(idx, NULL, s, size, NULL, out, r, w, options);

					(*t) = (*t)->next;
					break;
				}
			}

			if (scan_html(&text[(*t)->start])) {
				// Ignore HTML in DOCX output
				(*t) = (*t)->next;
			} else {
				// This is plain text that happens to be wrapped in <...>
				// <html> is handled elsewhere
				check_text(out, w);
				mmd_print_const(out, "&lt;");
				export_docx_tokens((*t)->child, text, len, out, r, w, options);
			}

			break;
		}

		case TOKEN_TABLE_CELL: {
			mmd_node * divider = (*t)->next;
			unsigned int span = 1;

			mmd_print_const(out, "<w:tc>");

			if (w->table_cell_count < w->table_col_count) {
				unsigned int remaining = w->table_col_count - w->table_cell_count;

				if (divider && divider->type == TOKEN_TABLE_DIVIDER && divider->len > 1) {
					span = divider->len > remaining ? remaining : divider->len;
				}
			}

			if (span > 1) {
				text_buffer_append_printf(out, "<w:tcPr><w:gridSpan w:val=\"%u\"/></w:tcPr>", span);
			}

			text_buffer_append_printf(out, "<w:p><w:pPr><w:pStyle w:val=\"%s\"/>", w->in_table_header ? "TableHeader" : "TableBody");

			if (w->table_cell_count < w->table_col_count) {
				switch (w->table_alignment[w->table_cell_count]) {
					case 'l':
					case 'L':
						mmd_print_const(out, "<w:jc w:val=\"left\"/>");
						break;

					case 'c':
					case 'C':
						mmd_print_const(out, "<w:jc w:val=\"center\"/>");
						break;

					case 'r':
					case 'R':
						mmd_print_const(out, "<w:jc w:val=\"right\"/>");
						break;
				}

				w->table_cell_count += span;
			}

			mmd_print_const(out, "</w:pPr>");

			export_docx_tokens((*t)->child, text, len, out, r, w, options);

			close_run(out, w);

			mmd_print_const(out, "</w:p></w:tc>");
			break;
		}

		default:
			if (rule.prefix) {
				text_buffer_append_text(out, rule.prefix, rule.prefix_len);
				w->padding = rule.pre_descent_padding;
			}

			if (rule.descent & DESCEND_CHILD) {
				if ((*t)->child) {
					export_docx_tokens((*t)->child, text, len, out, r, w, options);
				}
			}

			if (rule.descent & DESCEND_CONTENT) {
			}

			if (rule.descent & DESCEND_RAW) {
				if ((*t)->child) {
					// export_html_raw_text(&text[(*t)->child->start], (*t)->child->tail->start + (*t)->child->tail->len - (*t)->child->start, out);
				}
			}

			if (rule.descent == VERBATIM) {
				check_text(out, w);
				// Default to printing token
				text_buffer_append_text(out, &text[(*t)->start], (*t)->len);
			}

			if (rule.suffix) {
				text_buffer_append_text(out, rule.suffix, rule.suffix_len);
			}

			F(i, rule.skip) {
				(*t) = (*t)->next;
			}

			w->padding = 0;
			break;
	}
}


static void export_docx_tokens(mmd_node * t, const char * text, size_t len, text_buffer * out, read_ctx * r, write_ctx * w, uint32_t options) {
	while (t) {
		export_docx_token(&t, text, len, out, r, w, options);

		t = t->next;
	}
}


static int docx_heading_id(mmd_node * b, read_ctx * r, write_ctx * w) {
	for (size_t i = w->header_count; i < r->header_stack->size; i++) {
		header * h = stack_peek_index(r->header_stack, i);

		if (h && h->node == b) {
			w->header_count = (int)i + 1;
			return w->header_count;
		}
	}

	return 0;
}


static void export_docx_block(mmd_node * b, const char * para_style, const char * text, text_buffer * out, read_ctx * r, write_ctx * w, uint32_t options) {
	if (w->skip_blocks) {
		w->skip_blocks--;
		return;
	}

	docx_parse_rule rule = rules[b->type];

	switch (b->type) {
		case BLOCK_SETEXT_1:
		case BLOCK_SETEXT_2:
		case BLOCK_H1:
		case BLOCK_H2:
		case BLOCK_H3:
		case BLOCK_H4:
		case BLOCK_H5:
		case BLOCK_H6: {
			pad(out, 2, w);

			bool setext = b->type == BLOCK_SETEXT_1 || b->type == BLOCK_SETEXT_2;

			int level = b->type - (setext ? BLOCK_SETEXT_1 : BLOCK_H1) + read_ctx_get_header_level(r, FORMAT_DOCX);

			if (level < 0) {
				level = 0;
			} else if (level > 5) {
				level = 5;
			}

			mmd_print_const(out, "<w:p>");
			add_paragraph_properties(out, w, headers[level].id);

			int id = docx_heading_id(b, r, w);

			if (id) {
				text_buffer_append_printf(out, "<w:bookmarkStart w:id=\"%d\" w:name=\"MMDHeading%d\"/>", id, id);
			}

			export_docx_tokens(b->content, &text[b->start], b->len, out, r, w, options);

			text_buffer_trim_trailing_whitespace(out);

			close_run(out, w);

			if (id) {
				text_buffer_append_printf(out, "<w:bookmarkEnd w:id=\"%d\"/>", id);
			}

			mmd_print_const(out, "</w:p>");

			w->padding = 0;
		}
		break;

		case BLOCK_BLOCKQUOTE: {
			bool prev = w->in_recursive;

			w->in_recursive = true;
			w->blockquote_depth++;

			export_docx_blocks(b->child, &text[b->start], out, r, w, options);

			w->blockquote_depth--;
			w->in_recursive = prev;

			break;
		}

		case BLOCK_CODE_FENCED: {
			char * lang = copy_fence_language_specificer(&text[b->start]);

			if (lang) {
				if (strncmp("{=", lang, 2) == 0) {
					// This is raw source
					if (raw_filter_matches_format(lang, FORMAT_DOCX)) {
						mmd_print_const(out, "<w:p>");
						add_paragraph_properties(out, w, NULL);

						w->padding = 0;

						export_docx_lines_raw((mmd_line_node *)b->child, &text[b->start], out, w, w->in_recursive);

						w->padding = 1;

						close_run(out, w);
						mmd_print_const(out, "</w:p>");
					}

					free(lang);
					break;
				}

				free(lang);
			}

			mmd_print_const(out, "<w:p>");
			add_paragraph_properties(out, w, "CodeBlock");

			w->padding = 0;

			export_docx_lines_raw((mmd_line_node *)b->child, &text[b->start], out, w, w->in_recursive);

			close_run(out, w);
			mmd_print_const(out, "</w:p>");
			w->padding = 0;
		}
		break;

		case BLOCK_DEFINITION:
			for (mmd_node * p = b->child; p; p = p->next) {
				export_docx_block(p, "DefinitionDescription", &text[b->start], out, r, w, options);
			}

			break;

		case BLOCK_LIST_ENUMERATED:
		case BLOCK_LIST_ENUMERATED_LOOSE:
		case BLOCK_LIST_BULLETED:
		case BLOCK_LIST_BULLETED_LOOSE: {
			bool prev = w->in_recursive;
			int prev_level = w->list_level;
			int prev_id = w->list_num_id;

			w->in_recursive = true;

			if (b->type == BLOCK_LIST_ENUMERATED || b->type == BLOCK_LIST_ENUMERATED_LOOSE) {
				w->list_num_id = 2 + w->ordered_list_count++;
			} else {
				w->list_num_id = 1;
			}

			if (w->in_list_item && w->list_level < 8) {
				w->list_level++;
			}

			export_docx_blocks(b->child, &text[b->start], out, r, w, options);

			w->in_recursive = prev;
			w->list_level = prev_level;
			w->list_num_id = prev_id;

			break;
		}

		case BLOCK_LIST_ITEM:
		case BLOCK_LIST_ITEM_TIGHT: {
			int prev = w->list_num_id;
			bool prev_item = w->in_list_item;
			bool prev_compact = w->compact_after;

			w->in_list_item = true;

			for (mmd_node * p = b->child; p; p = p->next) {
				bool paragraph = p->type == BLOCK_PARA ||
								 p->type == BLOCK_DEFLIST ||
								 (p->type >= BLOCK_H1 && p->type <= BLOCK_H6) ||
								 p->type == BLOCK_SETEXT_1 || p->type == BLOCK_SETEXT_2;

				w->compact_after = b->type == BLOCK_LIST_ITEM_TIGHT &&
								   (prev_compact || (b->next && b->next->type == BLOCK_LIST_ITEM_TIGHT) || p->next);

				w->list_num_id = (p == b->child && paragraph) ? prev : 0;

				export_docx_block(p, NULL, &text[b->start], out, r, w, options);
			}

			w->list_num_id = prev;
			w->in_list_item = prev_item;
			w->compact_after = prev_compact;

			break;
		}

		default:
			pad(out, rule.padding, w);

			if (rule.prefix) {
				text_buffer_append_text(out, rule.prefix, rule.prefix_len);
				w->padding = rule.pre_descent_padding;
			}

			switch (b->type) {
				case BLOCK_CODE_INDENTED:
					add_paragraph_properties(out, w, "CodeBlock");
					break;

				case BLOCK_HR:
					add_paragraph_properties(out, w, "HorizontalRule");
					break;

				case BLOCK_PARA:
					add_paragraph_properties(out, w, para_style);
					break;

				case BLOCK_TABLE:
					write_ctx_get_table_alignments(w, b, &text[b->start]);

					F(i, w->table_col_count) {
						mmd_print_const(out, "<w:gridCol/>");
					}

					mmd_print_const(out, "</w:tblGrid>");
					break;

				case BLOCK_TABLE_HEADER:
					w->in_table_header = true;
					break;

				case BLOCK_TABLE_ROW:
					w->table_cell_count = 0;

					if (w->in_table_header) {
						mmd_print_const(out, "<w:trPr><w:tblHeader/></w:trPr>");
					}

					for (mmd_node * t = b->content; t; t = t->next) {
						if (t->type == TOKEN_TABLE_CELL) {
							export_docx_token(&t, &text[b->start], b->len, out, r, w, options);
						}
					}

					break;

				case BLOCK_TERM:
					add_paragraph_properties(out, w, "DefinitionTerm");
					w->list_num_id = 0;
					break;
			}

			if (rule.descent & DESCEND_CHILD) {
				export_docx_blocks(b->child, &text[b->start], out, r, w, options);
			}

			if (rule.descent & DESCEND_CONTENT) {
				export_docx_tokens(b->content, &text[b->start], b->len, out, r, w, options);
			}

			if (rule.descent & DESCEND_LINES) {
				if (w->in_recursive) {
					// export_html_lines_content(b->child, &text[b->start], out);
				} else {
					// export_html_lines(b->child, &text[b->start], out);
				}
			}

			if (rule.descent & DESCEND_LINES_RAW) {
				export_docx_lines_raw((mmd_line_node *)b->child, &text[b->start], out, w, true);
			}

			if (rule.descent & DESCEND_RAW) {

			}

			switch (b->type) {
				case BLOCK_TABLE_HEADER:
					w->in_table_header = false;
					break;
			}

			close_run(out, w);

			pad(out, rule.pad_post_descent, w);

			if (rule.suffix) {
				text_buffer_append_text(out, rule.suffix, rule.suffix_len);
			}

			w->padding = rule.post_suffix_padding;

			if (b->type == BLOCK_TABLE && table_has_caption(b)) {
				mmd_node * caption = b->next;

				pad(out, 2, w);
				mmd_print_const(out, "<w:p><w:pPr><w:pStyle w:val=\"Caption\"/></w:pPr>");

				export_docx_tokens(caption->content->child, &text[caption->start], caption->len, out, r, w, options);

				close_run(out, w);
				mmd_print_const(out, "</w:p>");

				w->padding = 0;
				w->skip_blocks = 1;
			}

			break;
	}
}


static void export_docx_blocks(mmd_node * b, const char * text, text_buffer * out, read_ctx * r, write_ctx * w, uint32_t options) {
	while (b) {
		export_docx_block(b, NULL, text, out, r, w, options);
		b = b->next;
	}
}


static char * relationships(void) {
	return my_strdup("<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n" \
					 "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">\n" \
					 "  <Relationship Id=\"rId1\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/officeDocument\" Target=\"word/document.xml\"/>\n" \
					 "</Relationships>\n"
					);
}


static char * content_types(write_ctx * w) {
	text_buffer * buf = text_buffer_new(0);

	mmd_print_const(buf, "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n" \
					"<Types xmlns=\"http://schemas.openxmlformats.org/package/2006/content-types\">\n" \
					"  <Default Extension=\"rels\" ContentType=\"application/vnd.openxmlformats-package.relationships+xml\"/>\n" \
					"  <Default Extension=\"xml\" ContentType=\"application/xml\"/>\n" \
					"  <Override PartName=\"/word/document.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.wordprocessingml.document.main+xml\"/>\n" \
					"  <Override PartName=\"/word/styles.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.wordprocessingml.styles+xml\"/>\n" \
					"  <Override PartName=\"/word/numbering.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.wordprocessingml.numbering+xml\"/>\n"
				   );

	if (w->used_note_stack->size) {
		mmd_print_const(buf, "  <Override PartName=\"/word/footnotes.xml\" "
						"ContentType=\"application/vnd.openxmlformats-officedocument.wordprocessingml.footnotes+xml\"/>\n");
	}

	mmd_print_const(buf, "</Types>\n");

	char * result = buf->text;
	text_buffer_free(buf, 0);

	return result;
}


static char * part_rels(write_ctx * w, bool document) {
	text_buffer * buf = text_buffer_new(0);

	mmd_print_const(buf, "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n" \
					"<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">\n");

	if (document) {
		mmd_print_const(buf,
						"    <Relationship Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/styles\" Id=\"rId7\" Target=\"styles.xml\" />\n" \
						"    <Relationship Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/numbering\" Id=\"rId8\" Target=\"numbering.xml\" />\n");

		if (w->used_note_stack->size) {
			mmd_print_const(buf, "    <Relationship Id=\"rId9\" "
							"Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/footnotes\" "
							"Target=\"footnotes.xml\"/>\n");
		}
	}

	stack * s = w->used_link_stack;

	F(i, (int)s->size) {
		const char * url = stack_peek_index(s, i);

		text_buffer_append_printf(buf,
								  "    <Relationship Id=\"rIdLink%d\" "
								  "Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/hyperlink\" "
								  "TargetMode=\"External\" Target=\"", i + 1);

		url_encode_text(url, strlen(url), buf);

		mmd_print_const(buf, "\"/>\n");
	}

	mmd_print_const(buf, "</Relationships>");

	char * result = buf->text;
	text_buffer_free(buf, 0);

	return result;
}


static char * styles(void) {
	text_buffer * buf = text_buffer_new(0);

	mmd_print_const(buf,
					"<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
					"<w:styles xmlns:r=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships\" xmlns:w=\"http://schemas.openxmlformats.org/wordprocessingml/2006/main\">\n"
					"  <w:style w:type=\"paragraph\" w:styleId=\"Normal\" w:default=\"1\">\n"
					"    <w:name w:val=\"Normal\"/>\n"
					"    <w:qFormat/>\n"
					"    <w:pPr>\n"
					"      <w:spacing w:after=\"160\"/>\n"
					"    </w:pPr>\n"
					"  </w:style>\n");

	F(i, (int)(sizeof(headers) / sizeof(headers[0]))) {
		text_buffer_append_printf(buf,
								  "  <w:style w:type=\"paragraph\" w:styleId=\"%s\">\n"
								  "    <w:name w:val=\"Heading %d\"/>\n"
								  "    <w:basedOn w:val=\"Normal\"/>\n"
								  "    <w:qFormat/>\n"
								  "    <w:pPr>\n"
								  "      <w:keepNext/>\n"
								  "      <w:keepLines/>\n"
								  "      <w:spacing w:before=\"%d\" w:after=\"%d\"/>\n"
								  "      <w:outlineLvl w:val=\"%d\"/>\n"
								  "    </w:pPr>\n"
								  "    <w:rPr>\n"
								  "%s"
								  "%s"
								  "      <w:sz w:val=\"%d\"/>\n"
								  "    </w:rPr>\n"
								  "  </w:style>\n",
								  headers[i].id, i + 1,
								  headers[i].before * 20, headers[i].after * 20, i,
								  headers[i].bold ? "      <w:b/>\n" : "",
								  headers[i].italic ? "      <w:i/>\n" : "",
								  headers[i].size * 2);
	}

	mmd_print_const(buf,
					"  <w:style w:type=\"character\" w:styleId=\"Hyperlink\">\n"
					"    <w:name w:val=\"Hyperlink\"/>\n"
					"    <w:rPr>\n"
					"      <w:color w:val=\"0563C1\"/>\n"
					"      <w:u w:val=\"single\"/>\n"
					"    </w:rPr>\n"
					"  </w:style>\n"
					"  <w:style w:type=\"character\" w:styleId=\"Code\">\n"
					"    <w:name w:val=\"Code\"/>\n"
					"    <w:rPr>\n"
					"      <w:rFonts w:ascii=\"Courier New\" w:hAnsi=\"Courier New\"/>\n"
					"    </w:rPr>\n"
					"  </w:style>\n"
					"  <w:style w:type=\"paragraph\" w:styleId=\"CodeBlock\">\n"
					"    <w:name w:val=\"Code Block\"/>\n"
					"    <w:basedOn w:val=\"Normal\"/>\n"
					"    <w:pPr>\n"
					"      <w:tabs>\n"
					"        <w:tab w:val=\"left\" w:pos=\"720\"/>\n"
					"        <w:tab w:val=\"left\" w:pos=\"1080\"/>\n"
					"        <w:tab w:val=\"left\" w:pos=\"1440\"/>\n"
					"        <w:tab w:val=\"left\" w:pos=\"1800\"/>\n"
					"        <w:tab w:val=\"left\" w:pos=\"2160\"/>\n"
					"      </w:tabs>\n"
					"      <w:ind w:left=\"360\"/>\n"
					"    </w:pPr>\n"
					"    <w:rPr>\n"
					"      <w:rFonts w:ascii=\"Courier New\" w:hAnsi=\"Courier New\"/>\n"
					"    </w:rPr>\n"
					"  </w:style>\n"
					"  <w:style w:type=\"paragraph\" w:styleId=\"DefinitionTerm\">\n"
					"    <w:name w:val=\"Definition Term\"/>\n"
					"    <w:basedOn w:val=\"Normal\"/>\n"
					"    <w:pPr>\n"
					"      <w:keepNext/>\n"
					"      <w:spacing w:after=\"0\"/>\n"
					"    </w:pPr>\n"
					"    <w:rPr>\n"
					"      <w:b/>\n"
					"    </w:rPr>\n"
					"  </w:style>\n"
					"  <w:style w:type=\"paragraph\" w:styleId=\"DefinitionDescription\">\n"
					"    <w:name w:val=\"Definition Description\"/>\n"
					"    <w:basedOn w:val=\"Normal\"/>\n"
					"    <w:pPr>\n"
					"      <w:ind w:left=\"360\"/>\n"
					"    </w:pPr>\n"
					"  </w:style>\n"
					"  <w:style w:type=\"paragraph\" w:styleId=\"BlockQuote\">\n"
					"    <w:name w:val=\"Block Quote\"/>\n"
					"    <w:basedOn w:val=\"Normal\"/>\n"
					"    <w:pPr>\n"
					"      <w:ind w:left=\"360\" w:right=\"360\"/>\n"
					"    </w:pPr>\n"
					"  </w:style>\n"
					"  <w:style w:type=\"paragraph\" w:styleId=\"HorizontalRule\">\n"
					"    <w:name w:val=\"Horizontal Rule\"/>\n"
					"    <w:basedOn w:val=\"Normal\"/>\n"
					"    <w:pPr>\n"
					"      <w:pBdr>\n"
					"        <w:bottom w:val=\"single\" w:sz=\"6\" w:space=\"0\" w:color=\"auto\"/>\n"
					"      </w:pBdr>\n"
					"      <w:spacing w:line=\"20\" w:lineRule=\"exact\"/>\n"
					"    </w:pPr>\n"
					"  </w:style>\n"
					"  <w:style w:type=\"character\" w:styleId=\"FootnoteReference\">\n"
					"    <w:name w:val=\"Footnote Reference\"/>\n"
					"    <w:rPr>\n"
					"      <w:vertAlign w:val=\"superscript\"/>\n"
					"    </w:rPr>\n"
					"  </w:style>\n"
					"  <w:style w:type=\"paragraph\" w:styleId=\"FootnoteText\">\n"
					"    <w:name w:val=\"Footnote Text\"/>\n"
					"    <w:basedOn w:val=\"Normal\"/>\n"
					"    <w:pPr>\n"
					"      <w:spacing w:after=\"60\"/>\n"
					"    </w:pPr>\n"
					"    <w:rPr>\n"
					"      <w:sz w:val=\"20\"/>\n"
					"    </w:rPr>\n"
					"  </w:style>\n"
					"  <w:style w:type=\"paragraph\" w:styleId=\"TableBody\">\n"
					"    <w:name w:val=\"Table Body\"/>\n"
					"    <w:basedOn w:val=\"Normal\"/>\n"
					"    <w:pPr>\n"
					"      <w:spacing w:after=\"0\"/>\n"
					"    </w:pPr>\n"
					"  </w:style>\n"
					"  <w:style w:type=\"paragraph\" w:styleId=\"TableHeader\">\n"
					"    <w:name w:val=\"Table Header\"/>\n"
					"    <w:basedOn w:val=\"TableBody\"/>\n"
					"    <w:rPr>\n"
					"      <w:b/>\n"
					"    </w:rPr>\n"
					"  </w:style>\n"
					"  <w:style w:type=\"table\" w:customStyle=\"1\" w:styleId=\"MMDTable\">\n"
					"    <w:name w:val=\"MultiMarkdown Table\"/>\n"
					"    <w:tblPr>\n"
					"      <w:tblBorders>\n"
					"        <w:top w:val=\"single\" w:sz=\"6\" w:color=\"666666\"/>\n"
					"        <w:left w:val=\"nil\"/>\n"
					"        <w:bottom w:val=\"single\" w:sz=\"6\" w:color=\"666666\"/>\n"
					"        <w:right w:val=\"nil\"/>\n"
					"        <w:insideH w:val=\"single\" w:sz=\"4\" w:color=\"D9D9D9\"/>\n"
					"        <w:insideV w:val=\"nil\"/>\n"
					"      </w:tblBorders>\n"
					"      <w:tblCellMar>\n"
					"        <w:top w:w=\"60\" w:type=\"dxa\"/>\n"
					"        <w:left w:w=\"100\" w:type=\"dxa\"/>\n"
					"        <w:bottom w:w=\"60\" w:type=\"dxa\"/>\n"
					"        <w:right w:w=\"100\" w:type=\"dxa\"/>\n"
					"      </w:tblCellMar>\n"
					"    </w:tblPr>\n"
					"  </w:style>\n"
					"  <w:style w:type=\"paragraph\" w:styleId=\"Caption\">\n"
					"    <w:name w:val=\"Caption\"/>\n"
					"    <w:basedOn w:val=\"Normal\"/>\n"
					"    <w:pPr>\n"
					"      <w:keepLines/>\n"
					"      <w:spacing w:before=\"60\"/>\n"
					"    </w:pPr>\n"
					"    <w:rPr>\n"
					"      <w:i/>\n"
					"    </w:rPr>\n"
					"  </w:style>\n"
					"</w:styles>\n");

	char * result = buf->text;
	text_buffer_free(buf, 0);

	return result;
}


static void export_docx_citations(text_buffer * out, read_ctx * r, write_ctx * w, uint32_t options) {
	stack * s = w->used_cite_stack;

	Fs(i, s->size) {
		endnote_def * e = stack_peek_index(s, i);
		mmd_node * p = e->content_node;

		pad(out, 2, w);

		mmd_print_const(out, "<w:p>");
		check_text(out, w);
		text_buffer_append_printf(out, "[%d] ", e->index);

		if (e->is_inline) {
			export_docx_tokens(p, e->text, e->len, out, r, w, options);
		} else if (p && p->content && p->content->next) {
			// Skip citation label
			export_docx_tokens(p->content->next->next, &e->text[p->start], p->len, out, r, w, options);
		}

		close_run(out, w);
		mmd_print_const(out, "</w:p>");
		w->padding = 0;

		// Additional paragraphs
		if (!e->is_inline && p) {
			export_docx_blocks(p->next, e->text, out, r, w, options);
		}
	}
}


static char * footnotes(read_ctx * r, write_ctx * w, uint32_t options) {
	text_buffer * buf = text_buffer_new(0);
	stack * s = w->used_note_stack;

	mmd_print_const(buf,
					"<w:footnotes xmlns:w=\"http://schemas.openxmlformats.org/wordprocessingml/2006/main\" xmlns:r=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships\">\n"
					"  <w:footnote w:type=\"separator\" w:id=\"-1\">\n"
					"    <w:p><w:r><w:separator/></w:r></w:p>\n"
					"  </w:footnote>\n"
					"  <w:footnote w:type=\"continuationSeparator\" w:id=\"0\">\n"
					"    <w:p><w:r><w:continuationSeparator/></w:r></w:p>\n"
					"  </w:footnote>\n");

	w->in_endnote = true;

	Fs(i, s->size) {
		endnote_def * e = stack_peek_index(s, i);

		text_buffer_append_printf(buf, "  <w:footnote w:id=\"%d\">\n", e->index);

		w->skip_endnote_label = !e->is_inline;

		if (e->content_node && MMD_NODE_IS_BLOCK(e->content_node)) {
			mmd_print_const(buf, "    ");
			w->padding = 2;
			export_docx_blocks(e->content_node, e->text, buf, r, w, options);
		} else {
			mmd_print_const(buf, "    <w:p>");
			add_paragraph_properties(buf, w, NULL);
			emit_docx_footnote_mark(buf);

			export_docx_tokens(e->content_node, e->text, e->len, buf, r, w, options);

			close_run(buf, w);

			mmd_print_const(buf, "</w:p>");
		}

		mmd_print_const(buf, "\n  </w:footnote>\n");
	}

	w->skip_endnote_label = false;
	w->in_endnote = false;

	mmd_print_const(buf, "</w:footnotes>\n");

	char * result = buf->text;
	text_buffer_free(buf, 0);

	return result;
}


static char * numbering(write_ctx * w) {
	text_buffer * buf = text_buffer_new(0);

	mmd_print_const(buf,
					"<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
					"<w:numbering xmlns:w=\"http://schemas.openxmlformats.org/wordprocessingml/2006/main\">\n"
					"  <w:abstractNum w:abstractNumId=\"0\">\n"
					"    <w:multiLevelType w:val=\"multilevel\"/>\n");

	F(i, 9) {
		text_buffer_append_printf(buf,
								  "    <w:lvl w:ilvl=\"%d\">\n"
								  "      <w:start w:val=\"1\"/>\n"
								  "      <w:numFmt w:val=\"bullet\"/>\n"
								  "      <w:lvlText w:val=\"&#x2022;\"/>\n"
								  "      <w:lvlJc w:val=\"left\"/>\n"
								  "      <w:pPr>\n"
								  "        <w:tabs>\n"
								  "          <w:tab w:val=\"num\" w:pos=\"%d\"/>\n"
								  "        </w:tabs>\n"
								  "        <w:ind w:left=\"%d\" w:hanging=\"360\"/>\n"
								  "      </w:pPr>\n"
								  "    </w:lvl>\n",
								  i, (720 * (i + 1)), (720 * (i + 1)));
	}

	mmd_print_const(buf,
					"  </w:abstractNum>\n"
					"  <w:abstractNum w:abstractNumId=\"1\">\n"
					"    <w:multiLevelType w:val=\"multilevel\"/>\n");

	F(i, 9) {
		text_buffer_append_printf(buf,
								  "    <w:lvl w:ilvl=\"%d\">\n"
								  "      <w:start w:val=\"1\"/>\n"
								  "      <w:numFmt w:val=\"decimal\"/>\n"
								  "      <w:lvlText w:val=\"%%%d.\"/>\n"
								  "      <w:lvlJc w:val=\"left\"/>\n"
								  "      <w:pPr>\n"
								  "        <w:tabs>\n"
								  "          <w:tab w:val=\"num\" w:pos=\"%d\"/>\n"
								  "        </w:tabs>\n"
								  "        <w:ind w:left=\"%d\" w:hanging=\"360\"/>\n"
								  "      </w:pPr>\n"
								  "    </w:lvl>\n",
								  i, i + 1, (720 * (i + 1)), (720 * (i + 1)));
	}

	mmd_print_const(buf,
					"  </w:abstractNum>\n"
					"  <w:num w:numId=\"1\">\n"
					"    <w:abstractNumId w:val=\"0\"/>\n"
					"  </w:num>\n");

	F(i, w->ordered_list_count) {
		text_buffer_append_printf(buf,
								  "  <w:num w:numId=\"%d\">\n"
								  "    <w:abstractNumId w:val=\"1\"/>\n",
								  i + 2);

		F(level, 9) {
			text_buffer_append_printf(buf,
									  "    <w:lvlOverride w:ilvl=\"%d\">\n"
									  "      <w:startOverride w:val=\"1\"/>\n"
									  "    </w:lvlOverride>\n",
									  level);
		}

		mmd_print_const(buf, "  </w:num>\n");
	}

	mmd_print_const(buf, "</w:numbering>\n");

	char * result = buf->text;
	text_buffer_free(buf, 0);

	return result;
}


static void export_docx_header(text_buffer * out) {
	mmd_print_const(out, "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n");

	mmd_print_const(out, "<w:document xmlns:w=\"http://schemas.openxmlformats.org/wordprocessingml/2006/main\""
					" xmlns:r=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships\""
					">\n  <w:body>\n");
}


static void export_docx_footer(text_buffer * out) {
	mmd_print_const(out, "  </w:body>\n</w:document>\n");
}


/// Precalculate lengths of all constant strings
void precalculate_docx_rules(docx_parse_rule * rules, int n) {
	F(i, n) {
		if (rules[i].prefix) {
			rules[i].prefix_len = (int) strlen(rules[i].prefix);
		}

		if (rules[i].suffix) {
			rules[i].suffix_len = (int) strlen(rules[i].suffix);
		}
	}
}


void export_docx(mmd_node * b, const char * text, text_buffer * out, read_ctx * r, uint32_t options, const char * source_path) {
	precalculate_docx_rules(rules, sizeof(rules) / sizeof(rules[0]));
	precalculate_quotes(single_quotes, sizeof(single_quotes) / sizeof((single_quotes[0])));
	precalculate_quotes(double_quotes, sizeof(double_quotes) / sizeof(double_quotes[0]));

	char * data;
	size_t len;

	if (source_path) {

	}

	// Process AST and create base file
	write_ctx * w = write_ctx_new();

	export_docx_header(out);

	export_docx_blocks(b, text, out, r, w, options);

	export_docx_citations(out, r, w, options);

	export_docx_footer(out);

	pad(out, 1, w);

	if (MMD_OUT_FORMAT_FROM_OPTS(options) == FORMAT_DOCX_FLAT) {
		write_ctx_free(w);
		return;
	}


	// Create zip archive
	mz_zip_archive * zip = malloc(sizeof(mz_zip_archive));
	mz_bool status = zip_new_archive(zip);


	// Create directories
	if (!mz_zip_writer_add_mem(zip, "_rels/", NULL, 0, MZ_NO_COMPRESSION)) {
		fprintf(stderr, "Error adding _rels directory to zip archive.\n");
	}

	if (!mz_zip_writer_add_mem(zip, "word/", NULL, 0, MZ_NO_COMPRESSION)) {
		fprintf(stderr, "Error adding _rels directory to zip archive.\n");
	}

	if (!mz_zip_writer_add_mem(zip, "word/_rels/", NULL, 0, MZ_NO_COMPRESSION)) {
		fprintf(stderr, "Error adding _rels directory to zip archive.\n");
	}


	// Create relationships
	data = relationships();
	len = strlen(data);

	if (!mz_zip_writer_add_mem(zip, "_rels/.rels", data, len, MZ_BEST_COMPRESSION)) {
		fprintf(stderr, "Error adding relationships to zip archive.\n");
	}

	free(data);


	// Create content types
	data = content_types(w);
	len = strlen(data);

	if (!mz_zip_writer_add_mem(zip, "[Content_Types].xml", data, len, MZ_BEST_COMPRESSION)) {
		fprintf(stderr, "Error adding content types to zip archive.\n");
	}

	free(data);


	// Add main content
	if (!mz_zip_writer_add_mem(zip, "word/document.xml", out->text, out->len, MZ_BEST_COMPRESSION)) {
		fprintf(stderr, "Error adding main content to zip archive.\n");
	}


	// Add document.xml.rels
	data = part_rels(w, true);
	len = strlen(data);

	if (!mz_zip_writer_add_mem(zip, "word/_rels/document.xml.rels", data, len, MZ_BEST_COMPRESSION)) {
		fprintf(stderr, "Error adding document.xml.rels content to zip archive.\n");
	}

	free(data);


	// Add footnotes.xml
	if (w->used_note_stack->size) {
		while (w->used_link_stack->size) {
			free(stack_pop(w->used_link_stack));
		}

		data = footnotes(r, w, options);
		len = strlen(data);

		if (!mz_zip_writer_add_mem(zip, "word/footnotes.xml", data, len, MZ_BEST_COMPRESSION)) {
			fprintf(stderr, "Error adding footnotes.xml to zip archive.\n");
		}

		free(data);

		// Add footnotes.xml.rels
		if (w->used_link_stack->size) {
			data = part_rels(w, false);
			len = strlen(data);

			if (!mz_zip_writer_add_mem(zip, "word/_rels/footnotes.xml.rels", data, len, MZ_BEST_COMPRESSION)) {
				fprintf(stderr, "Error adding footnotes.xml.rels to zip archive.\n");
			}

			free(data);
		}
	}


	// Add styles.xml
	data = styles();
	len = strlen(data);

	if (!mz_zip_writer_add_mem(zip, "word/styles.xml", data, len, MZ_BEST_COMPRESSION)) {
		fprintf(stderr, "Error adding styles.xml content to zip archive.\n");
	}

	free(data);


	// Add numbering.xml
	data = numbering(w);
	len = strlen(data);

	if (!mz_zip_writer_add_mem(zip, "word/numbering.xml", data, len, MZ_BEST_COMPRESSION)) {
		fprintf(stderr, "Error adding numbering.xml content to zip archive.\n");
	}

	free(data);


	// Finalize zip archive and insert in out text_buffer
	free(out->text);
	out->text = NULL;
	status = mz_zip_writer_finalize_heap_archive(zip, (void **) & (out->text), (size_t *) & (out->len));

	if (!status) {
		fprintf(stderr, "Error finalizing zip archive.\n");
		free(out->text);
		out->text = malloc(out->capacity + 1);
		out->len = 0;
	} else {
		out->capacity = out->len;
	}

	mz_zip_writer_end(zip);
	free(zip);

	write_ctx_free(w);
}
