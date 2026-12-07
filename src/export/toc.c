/**

	libMultiMarkdown7 -- C parser for Markdown with additional features and multiple output formats.

	@file toc.c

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


#include <stdlib.h>

#include "libMultiMarkdown7.h"

#include "toc.h"


void print_toc(int level, toc_node * t, text_buffer * out) {
	while (t) {
		//fprintf(stdout, "* (%d) (%zu:%zu:%zu) '%s' => '%s'\n", level, t->start, t->end, t->total, t->label, t->title);
		text_buffer_append_printf(out, "* (%d) (%zu:%zu:%zu) '%s' => '%s'\n", level, t->start, t->end, t->total, t->label, t->title);

		if (t->child) {
			print_toc(level + 1, t->child, out);
		}

		t = t->next;
	}
}

void export_toc(toc_node * t, const char * text, text_buffer * out) {
	if (text) {}

	print_toc(1, t, out);
}
