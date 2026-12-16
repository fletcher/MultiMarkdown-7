/**

	libMultiMarkdown7 -- C parser for Markdown with additional features and multiple output formats.

	@file toc_node.c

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
#include <string.h>

#if (defined(__WIN32) || defined(__WIN32__) || defined(_MSC_VER))
	#include <windows.h>
#endif

#include "libMultiMarkdown7.h"
#include "text_buffer.h"

#include "mmd_core.h"
#include "mmd_node.h"
#include "toc_node.h"

#include "mmd_utilities.h"

#include "vector_line_node.h"
#include "read_ctx.h"
#include "mmd_parser_hand_2.h"
#include "write_ctx.h"

#include "export_core.h"

#ifdef TEST
	#include "CuTest.h"
#endif



#define kDEFAULTCAPACITY (4096 * 8)		// How big should file_buffer start?

#define F(i,n) for(int i= 0;i<n;i++)


static int header_is_valid(header * h) {
	if (h->in_nested_block) {
		return 0;
	}

	char * peek = (char *) h->text;

	F(i, 3) {
		if (*peek == ' ') {
			peek++;
		}
	}

	switch (*peek) {
		case '\t':
		case '>':
		case ' ':
			return 0;
	}

	return 1;
}


static toc_node * extract_toc_entry(size_t len, size_t * counter, int level, read_ctx * r) {
	toc_node * t = NULL;	// First toc_node
	toc_node * w = NULL;	// Walker
	size_t section_end = len;

	header * h, * next;
	int h_level, next_level;

	while (*counter < r->header_stack->size) {
		h = stack_peek_index(r->header_stack, *counter);
		h_level = raw_level_for_header(h->node);

		if (!header_is_valid(h)) {
			(*counter)++;
			continue;
		}

		if (h_level >= level) {
			// This header is a direct descendant of the parent
			if (w) {
				w->total = h->node->start - w->start;
				w->next = calloc(1, sizeof(toc_node));
				w = w->next;
			} else {
				t = calloc(1, sizeof(toc_node));
				w = t;
			}

			if (w) {
				w->start = h->node->start;
				w->label = my_strdup(h->key);
				w->level = h_level;

				// mmd_node_tree_describe(h->node->content, stdout, NULL, 0);

				text_buffer * temp = text_buffer_new(0);
				export_plain_text(h->node->content, h->text, temp);

				// fwrite(temp->text, temp->len, 1, stdout);

				text_buffer_trim_trailing_newline(temp);
				text_buffer_trim_trailing_whitespace(temp);

				w->title = my_strndup(temp->text, temp->len);

				text_buffer_free(temp, 1);
			} else {
				// Error
				return NULL;
			}

loop:

			if (*counter < r->header_stack->size - 1) {
				next = stack_peek_index(r->header_stack, *counter + 1);
				next_level = raw_level_for_header(next->node);

				if (!header_is_valid(next)) {
					(*counter)++;
					goto loop;
				}

				w->end = next->text - h->text + w->start;

				if (next_level > h_level) {
					// This entry has children
					(*counter)++;
					w->child = extract_toc_entry(len, counter, h_level + 1, r);
				}
			} else {
				// This is the last entry in the document
				w->end = len;
			}
		} else {
			section_end = h->node->start;
			(*counter)--;
			break;
		}

		// Increment counter
		(*counter)++;
	}

	if (w) {
		w->total = section_end - w->start;
	}

	return t;
}


toc_node * read_ctx_get_toc(read_ctx * r, const char * text, size_t len) {
	size_t counter = 0;

	if (text && len) {}

	return extract_toc_entry(len, &counter, 0, r);
}

void toc_node_free(toc_node * t) {
	if (t) {
		free(t->title);
		free(t->label);

		if (t->child) {
			toc_node_tree_free(t->child);
		}

		free(t);
	}
}


void toc_node_tree_free(toc_node * t) {
	toc_node * next;

	while (t) {
		next = t->next;
		toc_node_free(t);
		t = next;
	}
}
