/**

	libMultiMarkdown7 -- C parser for Markdown with additional features and multiple output formats.

	@file vector.h

	@brief Generic vector support.  Your code references an array of desired type,
	but behind the scenes is a vector struct.

	See Test_vector() for an example of how to use this.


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


#ifndef VECTOR_LIBMULTIMARKDOWN7_H
#define VECTOR_LIBMULTIMARKDOWN7_H

#include <stddef.h>

typedef struct {
	size_t		len;
	size_t		capacity;
	char		data[];
} vector;


#define vec_header(v)			((vector *)((char *)(v) - offsetof(vector, data)))
#define vec_len(v)				((v) ? vec_header(v)->len : 0)
#define vec_capacity(v)			((v) ? vec_header(v)->capacity : 0)
#define vec_free(v)				((v) ? (free(vec_header(v)), (v) = NULL) : 0)
#define vec_remove(v, i)		vec_remove_fn((v), sizeof(*(v)), (i), 1)
#define vec_remove_n(v, i, n)	vec_remove_fn((v), sizeof(*(v)), (i), n)

#define vec_push(v, val) ( \
	vec_len(v) >= vec_capacity(v) ? (v) = vec_grow((v), sizeof(*(v))) : 0, \
	(v)[vec_header(v)->len++] = (val) \
)

#define vec_insert(v, i, val) ( \
	vec_len(v) >= vec_capacity(v) ? (v) = vec_grow((v), sizeof(*(v))) : 0, \
	(v)[vec_insert_fn((v), sizeof(*(v)), (i))] = (val) \
)

void * vec_grow(void * v, size_t elem_size);
void vec_remove_fn(void * v, size_t elem_size, size_t i, int n);
size_t vec_insert_fn(void * v, size_t elem_size, size_t i);

#endif
