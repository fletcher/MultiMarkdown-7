/**

	libMultiMarkdown7 -- C parser for Markdown with additional features and multiple output formats.

	@file vector.c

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


#include <assert.h>
#include <stdlib.h>
#include <string.h>

#include "vector.h"


#ifdef TEST
	#include "CuTest.h"
#endif


#define kDEFAULTCAPACITY 8

void * vec_grow(void * v, size_t elem_size) {
	size_t new_capacity = v ? vec_capacity(v) * 2 : kDEFAULTCAPACITY;

	vector * h = realloc(v ? vec_header(v) : NULL, sizeof(vector) + new_capacity * elem_size);

	if (!v) h->len = 0;

	h->capacity = new_capacity;

	return h->data;
}


void vec_remove_fn(void * v, size_t elem_size, size_t i, int n) {
	assert(i < vec_len(v));
	assert(n > 0);
	assert(i + n <= vec_len(v));

	vector * h = vec_header(v);
	char * p = (char *)v + i * elem_size;

	memmove(p, p + (n * elem_size), (h->len - i - n) * elem_size);

	h->len -= n;
}


size_t vec_insert_fn(void * v, size_t elem_size, size_t i) {
	assert(i <= vec_len(v));
	assert(vec_len(v) < vec_capacity(v));

	vector * h = vec_header(v);
	char * p = (char *)v + i * elem_size;

	memmove(p + elem_size, p, (h->len - i) * elem_size);

	h->len++;

	return i;
}


#ifdef TEST
void Test_vector(CuTest* tc) {
	int * arr = NULL;
	CuAssertIntEquals(tc, 0, vec_len(arr));
	CuAssertIntEquals(tc, 0, vec_capacity(arr));

	vec_push(arr, 8);

	CuAssertIntEquals(tc, 1, vec_len(arr));
	CuAssertIntEquals(tc, kDEFAULTCAPACITY, vec_capacity(arr));

	CuAssertIntEquals(tc, 8, arr[0]);

	vec_push(arr, 8);
	vec_push(arr, 16);
	vec_push(arr, 32);
	CuAssertIntEquals(tc, 4, vec_len(arr));

	vec_remove(arr, 1);
	CuAssertIntEquals(tc, 3, vec_len(arr));
	CuAssertIntEquals(tc, 8, arr[0]);
	CuAssertIntEquals(tc, 16, arr[1]);
	CuAssertIntEquals(tc, 32, arr[2]);

	vec_insert(arr, 1, 64);
	CuAssertIntEquals(tc, 4, vec_len(arr));
	CuAssertIntEquals(tc, 8, arr[0]);
	CuAssertIntEquals(tc, 64, arr[1]);
	CuAssertIntEquals(tc, 16, arr[2]);
	CuAssertIntEquals(tc, 32, arr[3]);

	vec_remove_n(arr, 1, 2);
	CuAssertIntEquals(tc, 2, vec_len(arr));
	CuAssertIntEquals(tc, 8, arr[0]);
	CuAssertIntEquals(tc, 32, arr[1]);

	vec_free(arr);
	CuAssertIntEquals(tc, 0, vec_len(arr));
	CuAssertIntEquals(tc, 0, vec_capacity(arr));
	CuAssertPtrEquals(tc, NULL, arr);
}
#endif
