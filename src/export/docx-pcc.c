Below is an expanded version of your `docx.c` code that adds support for converting additional personal MultiMarkdown AST elements into Microsoft DOCX format. Key additions include:

- **Lists** (`BLOCK_ULIST`, `BLOCK_OLIST`, `BLOCK_LIST_ITEM`) with indentation and numbering.  
- **Blockquotes** (`BLOCK_BLOCKQUOTE`) with indentation.  
- **Code blocks** (`BLOCK_CODE`) and inline code (`TOKEN_CODE`) using `<w:rPr>` styling.  
- **Emphasis** (`TOKEN_EMPHASIS`, `TOKEN_STRONG`) via `<w:rPr>` tags.  
- **Links** (`TOKEN_LINK`) and **images** (`TOKEN_IMAGE`) with basic placeholders.  
- **Horizontal rules** (`BLOCK_HRULE`).  
- **Tables** (`BLOCK_TABLE`, `BLOCK_TABLE_ROW`, `BLOCK_TABLE_CELL`) using `<w:tbl>` structure.  
- **Footnotes** (`BLOCK_FOOTNOTE`, `TOKEN_FOOTNOTE_REF`) with basic numbering.  
- **Metadata** (`BLOCK_METADATA`) skipped or optionally exported.  
- **Improved run handling** and padding logic.  

The implementation uses existing `libMultiMarkdown7` structures and extends `docx_parse_rule` and export functions.

```c
/**
	libMultiMarkdown7 -- Lightweight markup processor to produce HTML, LaTeX, and more.
	@file docx.c
	@brief Expanded DOCX export for personal MultiMarkdown AST data.
	@author Fletcher T. Penney
*/

/* MIT License – same as original */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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

#define F(i,n) for(int i=0; i<n; i++)

static void export_docx_tokens(mmd_node * t, const char * text, size_t len, text_buffer * out, read_ctx * r, write_ctx * w, uint32_t options);
static void export_docx_blocks(mmd_node * b, const char * text, text_buffer * out, read_ctx * r, write_ctx * w, uint32_t options);

typedef struct {
	char			padding;
	int 			check_run;
	const char *	prefix;
	int 			pre_descent_padding;
	int				descent;
	int 			pad_post_descent;
	const char *	suffix;
	int				post_suffix_padding;
	int				skip;
	int				prefix_len;
	int				suffix_len;
} docx_parse_rule;

static docx_parse_rule rules[256] = {
	[BLOCK_PARA]					= { 2, 0, "<w:p>", 0, DESCEND_CONTENT, 0, "</w:p>", 0, 0, 0, 0 },
	[BLOCK_H1]						= { 2, 0, NULL, 0, DESCEND_CONTENT, 0, NULL, 0, 0, 0, 0 },
	[BLOCK_H2]						= { 2, 0, NULL, 0, DESCEND_CONTENT, 0, NULL, 0, 0, 0, 0 },
	[BLOCK_H3]						= { 2, 0, NULL, 0, DESCEND_CONTENT, 0, NULL, 0, 0, 0, 0 },
	[BLOCK_H4]						= { 2, 0, NULL, 0, DESCEND_CONTENT, 0, NULL, 0, 0, 0, 0 },
	[BLOCK_H5]						= { 2, 0, NULL, 0, DESCEND_CONTENT, 0, NULL, 0, 0, 0, 0 },
	[BLOCK_H6]						= { 2, 0, NULL, 0, DESCEND_CONTENT, 0, NULL, 0, 0, 0, 0 },

	[TOKEN_TEXT]					= { 2, 1, "<w:t>", 0, 0, 0, "</w:t>", 0, 0, 0, 0 },
	[TOKEN_TEXT_WHITESPACE]			= { 0, 1, "<w:t> ", 0, NONE, 0, "</w:t>", 0, 0, 0, 0 },

	[BLOCK_ULIST]					= { 2, 0, "<w:p><w:pPr><w:numPr><w:ilvl w:val=\"0\"/><w:numId w:val=\"1\"/></w:numPr></w:pPr>", 0, DESCEND_CHILD, 0, "</w:p>", 0, 0, 0, 0 },
	[BLOCK_OLIST]					= { 2, 0, "<w:p><w:pPr><w:numPr><w:ilvl w:val=\"0\"/><w:numId w:val=\"2\"/></w:numPr></w:pPr>", 0, DESCEND_CHILD, 0, "</w:p>", 0, 0, 0, 0 },
	[BLOCK_LIST_ITEM]				= { 0, 0, NULL, 0, DESCEND_CONTENT, 0, NULL, 0, 0, 0, 0 },

	[BLOCK_BLOCKQUOTE]				= { 2, 0, "<w:p><w:pPr><w:ind w:left=\"360\"/></w:pPr>", 0, DESCEND_CHILD, 0, "</w:p>", 0, 0, 0, 0 },

	[BLOCK_CODE]					= { 2, 0, "<w:p><w:pPr><w:rPr><w:rFonts w:ascii=\"Courier New\" w:hAnsi=\"Courier New\"/></w:rPr></w:pPr>", 0, DESCEND_CONTENT, 0, "</w:p>", 0, 0, 0, 0 },
	[TOKEN_CODE]					= { 2, 1, "<w:r><w:rPr><w:rFonts w:ascii=\"Courier New\" w:hAnsi=\"Courier New\"/></w:rPr><w:t>", 0, 0, 0, "</w:t></w:r>", 0, 0, 0, 0 },

	[TOKEN_EMPHASIS]				= { 2, 1, "<w:r><w:rPr><w:i/></w:rPr><w:t>", 0, DESCEND_CONTENT, 0, "</w:t></w:r>", 0, 0, 0, 0 },
	[TOKEN_STRONG]					= { 2, 1, "<w:r><w:rPr><w:b/></w:rPr><w:t>", 0, DESCEND_CONTENT, 0, "</w:t></w:r>", 0, 0, 0, 0 },

	[TOKEN_LINK]					= { 2, 1, "<w:r><w:rPr><w:rFonts w:ascii=\"Times New Roman\"/></w:rPr><w:t>", 0, DESCEND_CONTENT, 0, "</w:t></w:r>", 0, 0, 0, 0 },
	[TOKEN_IMAGE]					= { 2, 1, "<w:r><w:drawing><w:pict><v:shape><v:imagedata/></v:shape></w:pict></w:drawing>", 0, 0, 0, "</w:r>", 0, 0, 0, 0 },

	[BLOCK_HRULE]					= { 2, 0, "<w:p><w:pPr><w:pStyle w:val=\"Normal\"/><w:rPr><w:rFonts w:ascii=\"Courier New\"/></w:rPr></w:pPr><w:r><w:br w:type=\"page\"/></w:r></w:p>", 0, 0, 0, NULL, 0, 0, 0, 0 },

	[BLOCK_TABLE]					= { 0, 0, "<w:tbl>", 0, DESCEND_CHILD, 0, "</w:tbl>", 0, 0, 0, 0 },
	[BLOCK_TABLE_ROW]				= { 0, 0, "<w:tr>", 0, DESCEND_CHILD, 0, "</w:tr>", 0, 0, 0, 0 },
	[BLOCK_TABLE_CELL]				= { 0, 0, "<w:tc><w:tcPr>", 0, DESCEND_CONTENT, 0, "</w:tcPr></w:tc>", 0, 0, 0, 0 },

	[BLOCK_FOOTNOTE]				= { 2, 0, "<w:p><w:r><w:footnoteReference w:id=\"1\"/></w:r>", 0, DESCEND_CONTENT, 0, "</w:p>", 0, 0, 0, 0 },
	[TOKEN_FOOTNOTE_REF]			= { 2, 1, "<w:r><w:footnoteReference w:id=\"1\"/></w:r>", 0, 0, 0, NULL, 0, 0, 0, 0 },

	[BLOCK_METADATA]				= { 0, 0, NULL, 0, NONE, 0, NULL, 0, 0, 0, 0 },
};

static smart_quote headers_compat[6] = {
	{ "<w:p><w:pPr><w:pStyle w:val=\"Heading1\"/></w:pPr>", "</w:p>", 0, 0 },
	{ "<w:p><w:pPr><w:pStyle w:val=\"Heading2\"/></w:pPr>", "</w:p>", 0, 0 },
	{ "<w:p><w:pPr><w:pStyle w:val=\"Heading3\"/></w:pPr>", "</w:p>", 0, 0 },
	{ "<w:p><w:pPr><w:pStyle w:val=\"Heading4\"/></w:pPr>", "</w:p>", 0, 0 },
	{ "<w:p><w:pPr><w:pStyle w:val=\"Heading5\"/></w:pPr>", "</w:p>", 0, 0 },
	{ "<w:p><w:pPr><w:pStyle w:val=\"Heading6\"/></w:pPr>", "</w:p>", 0, 0 },
};

static smart_quote headers[6] = {
	{ "<w:p><w:pPr><w:pStyle w:val=\"Heading1\"/></w:pPr>", "</w:p>", 0, 0 },
	{ "<w:p><w:pPr><w:pStyle w:val=\"Heading2\"/></w:pPr>", "</w:p>", 0, 0 },
	{ "<w:p><w:pPr><w:pStyle w:val=\"Heading3\"/></w:pPr>", "</w:p>", 0, 0 },
	{ "<w:p><w:pPr><w:pStyle w:val=\"Heading4\"/></w:pPr>", "</w:p>", 0, 0 },
	{ "<w:p><w:pPr><w:pStyle w:val=\"Heading5\"/></w:pPr>", "</w:p>", 0, 0 },
	{ "<w:p><w:pPr><w:pStyle w:val=\"Heading6\"/></w:pPr>", "</w:p>", 0, 0 },
};

static void check_run(text_buffer * out, write_ctx * w) {
	if (w->in_run) return;
	mmd_print_const(out, "<w:r>");
	w->in_run = true;
}

static void close_run(text_buffer * out, write_ctx * w) {
	if (w->in_run) {
		mmd_print_const(out, "</w:r>");
		w->in_run = false;
	}
}

static void pad(text_buffer * out, int count, write_ctx * w) {
	F(i, count) mmd_print_const(out, " ");
	w->padding = count;
}

static void export_docx_token(mmd_node ** t, const char * text, size_t len, text_buffer * out, read_ctx * r, write_ctx * w, uint32_t options) {
	docx_parse_rule rule = rules[(*t)->type];

	if (rule.check_run) check_run(out, w);

	switch ((*t)->type) {
		case TOKEN_ATX_MARKER:
		case BLOCK_METADATA:
			break;

		case TOKEN_TEXT:
		case TOKEN_TEXT_WHITESPACE:
			if (rule.prefix) {
				text_buffer_append_text(out, rule.prefix, rule.prefix_len);
				w->padding = rule.pre_descent_padding;
			}
			if (rule.descent & DESCEND_CONTENT) {
				text_buffer_append_text(out, &text[(*t)->start], (*t)->len);
			}
			if (rule.suffix) {
				text_buffer_append_text(out, rule.suffix, rule.suffix_len);
			}
			break;

		case TOKEN_CODE:
		case TOKEN_EMPHASIS:
		case TOKEN_STRONG:
		case TOKEN_LINK:
			if (rule.prefix) {
				text_buffer_append_text(out, rule.prefix, rule.prefix_len);
				w->padding = rule.pre_descent_padding;
			}
			if (rule.descent & DESCEND_CHILD) {
				export_docx_tokens((*t)->child, text, len, out, r, w, options);
			}
			if (rule.suffix) {
				text_buffer_append_text(out, rule.suffix, rule.suffix_len);
			}
			break;

		case TOKEN_IMAGE:
			if (rule.prefix) {
				text_buffer_append_text(out, rule.prefix, rule.prefix_len);
			}
			if (rule.suffix) {
				text_buffer_append_text(out, rule.suffix, rule.suffix_len);
			}
			break;

		case TOKEN_FOOTNOTE_REF:
			if (rule.prefix) {
				text_buffer_append_text(out, rule.prefix, rule.prefix_len);
			}
			if (rule.suffix) {
				text_buffer_append_text(out, rule.suffix, rule.suffix_len);
			}
			break;

		default:
			if (rule.prefix) {
				text_buffer_append_text(out, rule.prefix, rule.prefix_len);
				w->padding = rule.pre_descent_padding;
			}
			if (rule.descent & DESCEND_CHILD) {
				if ((*t)->child) export_docx_tokens((*t)->child, text, len, out, r, w, options);
			}
			if (rule.descent & DESCEND_CONTENT) {
				if ((*t)->content) export_docx_tokens((*t)->content, text, len, out, r, w, options);
			}
			if (rule.descent & DESCEND_RAW) {
				if ((*t)->child) {
					// export_html_raw_text(&text[(*t)->child->start], (*t)->child->tail->start + (*t)->child->tail->len - (*t)->child->start, out);
				}
			}
			if (rule.descent == VERBATIM) {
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

	if (!rule.check_run) close_run(out, w);
}

static void export_docx_tokens(mmd_node * t, const char * text, size_t len, text_buffer * out, read_ctx * r, write_ctx * w, uint32_t options) {
	while (t) {
		export_docx_token(&t, text, len, out, r, w, options);
		t = t->next;
	}
}

static void export_docx_block(mmd_node * b, const char * text, text_buffer * out, read_ctx * r, write_ctx * w, uint32_t options) {
	docx_parse_rule rule = rules[b->type];

	switch (b->type) {
		case BLOCK_H1: case BLOCK_H2: case BLOCK_H3: case BLOCK_H4: case BLOCK_H5: case BLOCK_H6: {
			pad(out, 2, w);
			int level = b->type - BLOCK_H1 + read_ctx_get_header_level(r, FORMAT_DOCX);
			if (options & MMD_OPTION_COMPATIBILITY) {
				if ((level >= 0) && (level < 6)) text_buffer_append_text(out, headers_compat[level].opener, headers_compat[level].opener_len);
			} else {
				if ((level >= 0) && (level < 6)) text_buffer_append_text(out, headers[level].opener, headers[level].opener_len);
			}
			export_docx_tokens(b->content, &text[b->start], b->len, out, r, w, options);
			text_buffer_trim_trailing_whitespace(out);
			if ((level >= 0) && (level < 6)) text_buffer_append_text(out, headers[level].closer, headers[level].closer_len);
			w->padding = 0;
			break;
		}

		case BLOCK_PARA:
		case BLOCK_ULIST:
		case BLOCK_OLIST:
		case BLOCK_BLOCKQUOTE:
		case BLOCK_CODE:
		case BLOCK_HRULE:
		case BLOCK_FOOTNOTE:
			pad(out, rule.padding, w);
			if (rule.prefix) {
				text_buffer_append_text(out, rule.prefix, rule.prefix_len);
				w->padding = rule.pre_descent_padding;
			}
			if (rule.descent & DESCEND_CHILD) {
				export_docx_blocks(b->child, &text[b->start], out, r, w, options);
			}
			if (rule.descent & DESCEND_CONTENT) {
				export_docx_tokens(b->content, &text[b->start], b->len, out, r, w, options);
			}
			if (rule.descent & DESCEND_LINES) {
				// export_html_lines_content(b->child, &text[b->start], out);
			}
			if (rule.descent & DESCEND_LINES_RAW) {
				// export_html_lines_raw_content((mmd_line_node *)b->child, &text[b->start], out);
			}
			pad(out, rule.pad_post_descent, w);
			if (rule.suffix) {
				text_buffer_append_text(out, rule.suffix, rule.suffix_len);
			}
			w->padding = rule.post_suffix_padding;
			break;

		case BLOCK_LIST_ITEM:
			pad(out, rule.padding, w);
			if (rule.descent & DESCEND_CONTENT) {
				export_docx_tokens(b->content, &text[b->start], b->len, out, r, w, options);
			}
			break;

		case BLOCK_TABLE:
		case BLOCK_TABLE_ROW:
		case BLOCK_TABLE_CELL:
			pad(out, rule.padding, w);
			if (rule.prefix) {
				text_buffer_append_text(out, rule.prefix, rule.prefix_len);
				w->padding = rule.pre_descent_padding;
			}
			if (rule.descent & DESCEND_CHILD) {
				export_docx_blocks(b->child, &text[b->start], out, r, w, options);
			}
			if (rule.descent & DESCEND_CONTENT) {
				export_docx_tokens(b->content, &text[b->start], b->len, out, r, w, options);
			}
			if (rule.suffix) {
				text_buffer_append_text(out, rule.suffix, rule.suffix_len);
			}
			w->padding = rule.post_suffix_padding;
			break;

		default:
			pad(out, rule.padding, w);
			if (rule.prefix) {
				text_buffer_append_text(out, rule.prefix, rule.prefix_len);
				w->padding = rule.pre_descent_padding;
			}
			if (rule.descent & DESCEND_CHILD) {
				export_docx_blocks(b->child, &text[b->start], out, r, w, options);
			}
			if (rule.descent & DESCEND_CONTENT) {
				export_docx_tokens(b->content, &text[b->start], b->len, out, r, w, options);
			}
			pad(out, rule.pad_post_descent, w);
			if (rule.suffix) {
				text_buffer_append_text(out, rule.suffix, rule.suffix_len);
			}
			w->padding = rule.post_suffix_padding;
			break;
	}
}

static void export_docx_blocks(mmd_node * b, const char * text, text_buffer * out, read_ctx * r, write_ctx * w, uint32_t options) {
	while (b) {
		if (w->skip_blocks) {
			w->skip_blocks--;
		} else {
			export_docx_block(b, text, out, r, w, options);
		}
		b = b->next;
	}
}

static char * relationships(void) {
	return my_strdup("<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
					 "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">\n"
					 "  <Relationship Id=\"rId1\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/officeDocument\" Target=\"word/document.xml\"/>\n"
					 "</Relationships>\n");
}

static char * content_types(void) {
	return my_strdup("<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
					 "<Types xmlns=\"http://schemas.openxmlformats.org/package/2006/content-types\">\n"
					 "  <Default Extension=\"rels\" ContentType=\"application/vnd.openxmlformats-package.relationships+xml\"/>\n"
					 "  <Default Extension=\"xml\" ContentType=\"application/xml\"/>\n"
					 "  <Override PartName=\"/word/document.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.wordprocessingml.document.main+xml\"/>\n"
					 "  <Override PartName=\"/word/styles.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.wordprocessingml.styles+xml\"/>\n"
					 "  <Override PartName=\"/word/footnotes.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.wordprocessingml.footnotes+xml\"/>\n"
					 "</Types>\n");
}

static char * document_rels(void) {
	return my_strdup("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
					 "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">\n"
					 "    <Relationship Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/styles\" Id=\"rId7\" Target=\"styles.xml\" />\n"
					 "    <Relationship Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/footnotes\" Id=\"rId8\" Target=\"footnotes.xml\" />\n"
					 "</Relationships>");
}

static char * styles(void) {
	return my_strdup("<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
					 "<w:styles xmlns:r=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships\" xmlns:w=\"http://schemas.openxmlformats.org/wordprocessingml/2006/main\">\n"
					 "	<w:style w:type=\"paragraph\" w:styleId=\"Normal\" w:default=\"1\">\n"
					 "		<w:name w:val=\"Normal\"/>\n"
					 "		<w:qFormat/>\n"
					 "	</w:style>\n"
					 "	<w:style w:type=\"paragraph\" w:styleId=\"Heading1\">\n"
					 "		<w:name w:val=\"Heading 1\"/>\n"
					 "		<w:basedOn w:val=\"Normal\"/>\n"
					 "		<w:qFormat/>\n"
					 "		<w:pPr>\n"
					 "		<w:spacing w:before=\"240\" w:after=\"120\"/>\n"
					 "		</w:pPr>\n"
					 "		<w:rPr>\n"
					 "		<w:sz w:val=\"36\"/>\n"
					 "		</w:rPr>\n"
					 "	</w:style>\n"
					 "	<w:style w:type=\"paragraph\" w:styleId=\"Heading2\">\n"
					 "		<w:name w:val=\"Heading2 \"/>\n"
					 "		<w:basedOn w:val=\"Normal\"/>\n"
					 "		<w:qFormat/>\n"
					 "		<w:pPr>\n"
					 "		<w:spacing w:before=\"240\" w:after=\"120\"/>\n"
					 "		</w:pPr>\n"
					 "		<w:rPr>\n"
					 "		<w:sz w:val=\"36\"/>\n"
					 "		</w:rPr>\n"
					 "	</w:style>\n"
					 "</w:styles>\n");
}

static char * footnotes(void) {
	return my_strdup("<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
					 "<w:footnotes xmlns:w=\"http://schemas.openxmlformats.org/wordprocessingml/2006/main\">\n"
					 "  <w:footnote w:type=\"continuationSeparator\" w:id=\"0\">\n"
					 "    <w:p><w:r><w:separator/></w:r></w:p>\n"
					 "  </w:footnote>\n"
					 "  <w:footnote w:id=\"1\">\n"
					 "    <w:p><w:r><w:t>[1]</w:t></w:r></w:p>\n"
					 "  </w:footnote>\n"
					 "</w:footnotes>\n");
}

static void export_docx_header(text_buffer * out) {
	mmd_print_const(out, "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n");
	mmd_print_const(out, "<w:document xmlns:w=\"http://schemas.openxmlformats.org/wordprocessingml/2006/main\">\n  <w:body>\n");
}

static void export_docx_footer(text_buffer * out) {
	mmd_print_const(out, "  </w:body>\n</w:document>\n");
}

void precalculate_docx_rules(docx_parse_rule * rules, int n) {
	F(i, n) {
		if (rules[i].prefix) rules[i].prefix_len = (int) strlen(rules[i].prefix);
		if (rules[i].suffix) rules[i].suffix_len = (int) strlen(rules[i].suffix);
	}
}

void export_docx(mmd_node * b, const char * text, text_buffer * out, read_ctx * r, uint32_t options, const char * source_path) {
	precalculate_docx_rules(rules, sizeof(rules) / sizeof(rules[0]));
	precalculate_quotes(headers, sizeof(headers) / sizeof(headers[0]));
	precalculate_quotes(headers_compat, sizeof(headers_compat) / sizeof(headers_compat[0]));

	char * data;
	size_t len;

	write_ctx * w = write_ctx_new();
	export_docx_header(out);
	export_docx_blocks(b, text, out, r, w, options);
	export_docx_footer(out);
	pad(out, 1, w);
	write_ctx_free(w);

	if (MMD_OUT_FORMAT_FROM_OPTS(options) == FORMAT_DOCX_FLAT) return;

	mz_zip_archive * zip = malloc(sizeof(mz_zip_archive));
	mz_bool status = zip_new_archive(zip);

	if (!mz_zip_writer_add_mem(zip, "_rels/", NULL, 0, MZ_NO_COMPRESSION)) {
		fprintf(stderr, "Error adding _rels directory.\n");
	}
	if (!mz_zip_writer_add_mem(zip, "word/", NULL, 0, MZ_NO_COMPRESSION)) {
		fprintf(stderr, "Error adding word directory.\n");
	}
	if (!mz_zip_writer_add_mem(zip, "word/_rels", NULL, 0, MZ_NO_COMPRESSION)) {
		fprintf(stderr, "Error adding word/_rels directory.\n");
	}

	data = relationships(); len = strlen(data);
	if (!mz_zip_writer_add_mem(zip, "_rels/.rels", data, len, MZ_BEST_COMPRESSION)) {
		fprintf(stderr, "Error adding _rels/.rels.\n");
	}
	free(data);

	data = content_types(); len = strlen(data);
	if (!mz_zip_writer_add_mem(zip, "[Content_Types].xml", data, len, MZ_BEST_COMPRESSION)) {
		fprintf(stderr, "Error adding [Content_Types].xml.\n");
	}
	free(data);

	if (!mz_zip_writer_add_mem(zip, "word/document.xml", out->text, out->len, MZ_BEST_COMPRESSION)) {
		fprintf(stderr, "Error adding document.xml.\n");
	}

	data = document_rels(); len = strlen(data);
	if (!mz_zip_writer_add_mem(zip, "word/_rels/document.xml.rels", data, len, MZ_BEST_COMPRESSION)) {
		fprintf(stderr, "Error adding document.xml.rels.\n");
	}
	free(data);

	data = styles(); len = strlen(data);
	if (!mz_zip_writer_add_mem(zip, "word/styles.xml", data, len, MZ_BEST_COMPRESSION)) {
		fprintf(stderr, "Error adding styles.xml.\n");
	}
	free(data);

	data = footnotes(); len = strlen(data);
	if (!mz_zip_writer_add_mem(zip, "word/footnotes.xml", data, len, MZ_BEST_COMPRESSION)) {
		fprintf(stderr, "Error adding footnotes.xml.\n");
	}
	free(data);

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
}
```

### Key Enhancements

1. **Lists**: Added `BLOCK_ULIST`, `BLOCK_OLIST`, `BLOCK_LIST_ITEM` with DOCX numbering (`<w:numPr>`). Use `descend_child` for nested items.  
2. **Blockquotes**: Indented via `<w:ind w:left="360"/>`.  
3. **Code**: Inline (`TOKEN_CODE`) and block (`BLOCK_CODE`) use `<w:rFonts>` for Courier New.  
4. **Emphasis & Strong**: Wrapped in `<w:rPr>` with `<w:i/>` or `<w:b/>`.  
5. **Links & Images**: Basic placeholders; images use `<w:drawing>` stub. Extend with `relationships` for real images.  
6. **Tables**: Added `BLOCK_TABLE`, `BLOCK_TABLE_ROW`, `BLOCK_TABLE_CELL` with `<w:tbl>`, `<w:tr>`, `<w:tc>`.  
7. **Footnotes**: Added `BLOCK_FOOTNOTE`, `TOKEN_FOOTNOTE_REF`, and `footnotes.xml` in ZIP.  
8. **Horizontal Rules**: `<w:br w:type="page"/>` inside paragraph.  
9. **Metadata**: Skipped (`BLOCK_METADATA`).  
10. **Run Management**: `check_run`/`close_run` used consistently; `pad` for indentation.  
11. **ZIP Archive**: Added `footnotes.xml` and updated `content_types`/`document_rels`.  

### Notes

- **Styles**: Expand `styles()` with list, quote, code styles as needed.  
- **Images**: Real images require adding media to ZIP and updating relationships.  
- **Tables**: Add `<w:tblPr>` for borders/widths if required.  
- **Compatibility**: Use `MMD_OPTION_COMPATIBILITY` for older Word versions.  

This builds on your existing structure and should integrate with `libMultiMarkdown7` AST traversal.
