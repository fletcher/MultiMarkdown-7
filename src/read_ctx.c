/**

	libMultiMarkdown7 -- Lightweight markup processor to produce HTML, LaTeX, and more.

	@file read_ctx.c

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


#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>

#include "libMultiMarkdown7.h"
#include "read_ctx.h"
#include "mmd_node.h"
#include "mmd_span_parser.h"
#include "mmd_utilities.h"
#include "stack.h"

#include "assets.h"


void read_ctx_init(read_ctx * c, uint32_t options) {
	if (c) {
		c->allow_meta = !((options & MMD_OPTION_COMPATIBILITY) == MMD_OPTION_COMPATIBILITY);

		c->write_complete = ((options & MMD_OPTION_COMPLETE) == MMD_OPTION_COMPLETE);
		c->write_snippet = ((options & MMD_OPTION_SNIPPET) == MMD_OPTION_SNIPPET);

		c->base_header_level = MMD_HEADER_LEVEL_DISABLED;
		c->epub_header_level = MMD_HEADER_LEVEL_DISABLED;
		c->html_header_level = MMD_HEADER_LEVEL_DISABLED;
		c->latex_header_level = MMD_HEADER_LEVEL_DISABLED;
		c->beamer_header_level = MMD_HEADER_LEVEL_DISABLED;

		c->language = MMD_LANGUAGE_FROM_OPTS(options);
		c->quotes_language = MMD_SMART_QUOTE_FROM_OPTS(options);

		c->token_pair_stack = stack_new(32);

		c->header_stack = stack_new(16);
		c->random_header_seed = (uint16_t) rand();

		c->critic_stack = stack_new(8);
	}
}


read_ctx * read_ctx_new(uint32_t options) {
	read_ctx * c = calloc(1, sizeof(read_ctx));

	read_ctx_init(c, options);

	return c;
}


void header_free(header * h) {
	if (h) {
		free(h->key);
		free(h);
	}
}


void critic_free(critic_markup * cm) {
	free(cm);
}


void meta_free(meta * m) {
	if (m) {
		free(m->key);
		free(m->value);
		free(m);
	}
}


void tag_free(tag * t) {
	if (t) {
		free(t->key);
		free(t);
	}
}


void link_def_free(link_def * l) {
	if (l) {
		free(l->key);
		free(l->url);
		free(l->title);

		attr * a = l->attributes;
		attr * next;

		while (a) {
			next = a->next;

			free(a->key);
			free(a->value);
			free(a);

			a = next;
		}

		free(l);
	}
}


void abbr_def_free(abbr_def * a) {
	if (a) {
		free(a->key);
		free(a->expansion);
		free(a);
	}
}


void endnote_def_free(endnote_def * e) {
	if (e) {
		free(e->key);
		free(e);
	}
}


static void asset_free(asset * a) {
	if (a) {
		free(a->url);
		free(a->uuid);
		free(a->data);

		free(a);
	}
}


static void file_path_free(file_path * f) {
	if (f) {
		free(f->path);

		free(f);
	}
}


void read_ctx_reset(read_ctx * c, uint32_t options) {
	if (c) {
		while (c->header_stack->size) {
			header_free(stack_pop(c->header_stack));
		}

		while (c->critic_stack->size) {
			critic_free(stack_pop(c->critic_stack));
		}

		meta * m, * m_tmp;

		HASH_ITER(hh, c->meta_hash, m, m_tmp) {
			HASH_DEL(c->meta_hash, m);
			meta_free(m);
		}

		tag * t, * t_tmp;

		HASH_ITER(hh, c->tag_hash, t, t_tmp) {
			HASH_DEL(c->tag_hash, t);
			tag_free(t);
		}

		link_def * l, * l_tmp;

		HASH_ITER(hh, c->link_def_hash, l, l_tmp) {
			HASH_DEL(c->link_def_hash, l);
			link_def_free(l);
		}

		abbr_def * a, * a_tmp;

		HASH_ITER(hh, c->abbr_def_hash, a, a_tmp) {
			HASH_DEL(c->abbr_def_hash, a);
			abbr_def_free(a);
		}

		endnote_def * e, * e_tmp;

		HASH_ITER(hh, c->cite_def_hash, e, e_tmp) {
			HASH_DEL(c->cite_def_hash, e);
			endnote_def_free(e);
		}

		HASH_ITER(hh, c->glos_def_hash, e, e_tmp) {
			HASH_DEL(c->glos_def_hash, e);
			endnote_def_free(e);
		}

		HASH_ITER(hh, c->note_def_hash, e, e_tmp) {
			HASH_DEL(c->note_def_hash, e);
			endnote_def_free(e);
		}

		asset * s, * s_tmp;

		HASH_ITER(hh, c->asset_hash, s, s_tmp) {
			HASH_DEL(c->asset_hash, s);
			asset_free(s);
		}

		file_path * f, * f_tmp;

		HASH_ITER(hh, c->failed_file_hash, f, f_tmp) {
			HASH_DEL(c->failed_file_hash, f);
			file_path_free(f);
		}

		HASH_ITER(hh, c->transclusion_hash, f, f_tmp) {
			HASH_DEL(c->transclusion_hash, f);
			file_path_free(f);
		}

		stack_free(c->header_stack);
		stack_free(c->critic_stack);
		stack_free(c->token_pair_stack);

		memset(c, 0, sizeof(read_ctx));

		read_ctx_init(c, options);
	}
}

void read_ctx_free(read_ctx * c) {
	if (c) {
		read_ctx_reset(c, 0);

		stack_free(c->header_stack);

		stack_free(c->token_pair_stack);

		stack_free(c->critic_stack);

		free(c);
	}
}


void read_ctx_store_abbr(read_ctx * c, abbr_def * a) {
	if (c && a) {
		abbr_def * temp;

		// Store in hash using key
		if (a->key && a->key[0] != '\0') {
			HASH_FIND_STR(c->abbr_def_hash, a->key, temp);

			// Don't replace existing abbr with same key
			if (!temp) {
				HASH_ADD_KEYPTR(hh, c->abbr_def_hash, a->key, strlen(a->key), a);
			} else {
				abbr_def_free(a);
			}
		} else {
			abbr_def_free(a);
		}
	}
}


void read_ctx_store_link(read_ctx * c, link_def * l, bool auto_generated) {
	if (c && l) {
		link_def * temp;

		// Store in hash using key
		if (l->key && l->key[0] != '\0') {
			HASH_FIND_STR(c->link_def_hash, l->key, temp);

			if (!temp) {
				// No prior link with same key
				HASH_ADD_KEYPTR(hh, c->link_def_hash, l->key, strlen(l->key), l);
			} else {
				if (temp->auto_generated && !auto_generated) {
					// Replace auto_generated link with a non-auto_generated link
					HASH_DEL(c->link_def_hash, temp);
					link_def_free(temp);
					HASH_ADD_KEYPTR(hh, c->link_def_hash, l->key, strlen(l->key), l);
				} else {
					link_def_free(l);
				}
			}
		} else {
			link_def_free(l);
		}
	}
}


void read_ctx_store_internal_link(read_ctx * c, const char * text, size_t len, bool require_odd_count, bool auto_generated) {
	if (c && text && len) {
		link_def * l = calloc(1, sizeof(link_def));

		l->key = html_id_from_text(text, len, require_odd_count);

		l->url = malloc(sizeof(char) * (strlen(l->key) + 2));
		l->url[0] = '#';
		memcpy(&l->url[1], l->key, strlen(l->key) + 1);
		l->url_len = strlen(l->url);

		l->auto_generated = auto_generated;

		read_ctx_store_link(c, l, auto_generated);
	}
}


void read_ctx_store_internal_link_key(read_ctx * c, const char * key, size_t key_len, bool auto_generated) {
	if (c && key && key_len) {
		// Only if it doesn't exist already
		link_def * temp;
		HASH_FIND_STR(c->link_def_hash, key, temp);

		if (!temp) {
			link_def * l = calloc(1, sizeof(link_def));

			l->key = my_strndup(key, key_len);
			l->url = malloc(sizeof(char) * (key_len + 2));
			l->url[0] = '#';
			memcpy(&l->url[1], l->key, key_len + 1);
			l->url_len = key_len + 1;

			l->auto_generated = auto_generated;

			read_ctx_store_link(c, l, auto_generated);
		}
	}
}


void read_ctx_store_header(read_ctx * c, const char * text, size_t len, mmd_node * n, const char * key, size_t key_len, size_t c_start, size_t c_len) {
	if (c && text && n && len) {
		char fallback[32];

		if (!key || !key_len) {
			snprintf(fallback, sizeof(fallback), "heading-%zu", c->header_stack->size + (size_t) 1);
			key = fallback;
			key_len = strlen(key);
			read_ctx_store_internal_link_key(c, key, key_len, true);
		}

		header * h = calloc(1, sizeof(header));

		h->key = my_strndup(key, key_len);
		h->node = n;
		h->text = text;
		h->text_len = len;
		h->c_start = c_start;
		h->c_len = c_len;
		h->in_nested_block = c->is_list_item || c->is_definition || c->is_endnote;

		stack_push(c->header_stack, h);
	}
}


void read_ctx_store_critic_markup(read_ctx * c, unsigned char type, size_t start, size_t len) {
	if (c && len) {
		if (type == TOKEN_PAIR_CM_SUB_ADD) {
			critic_markup * last = stack_peek(c->critic_stack);

			if (last && last->type == TOKEN_PAIR_CM_SUB_DEL && last->start + last->len - 2 == start) {
				last->len += len - 2;

				return;
			}
		} else if (type == TOKEN_PAIR_CM_COM) {
			critic_markup * last = stack_peek(c->critic_stack);

			if (last && last->type != TOKEN_PAIR_CM_COM && last->start + last->len == start) {
				last->len += len;

				return;
			}
		}

		critic_markup * cm = calloc(1, sizeof(critic_markup));

		cm->type = type;
		cm->start = start;
		cm->len = len;

		stack_push(c->critic_stack, cm);
	}
}


abbr_def * read_ctx_get_abbr(read_ctx * c, char * key) {
	abbr_def * a = NULL;

	if (c && key && c->abbr_def_hash) {
		HASH_FIND_STR(c->abbr_def_hash, key, a);
	}

	return a;
}


link_def * read_ctx_get_link(read_ctx * c, char * key) {
	if (key == NULL) {
		return NULL;
	}

	link_def * l = NULL;

	if (c && c->link_def_hash) {
		HASH_FIND_STR(c->link_def_hash, key, l);
	}

	if (!l) {
		// Try case insensitive
		char * id = key;

		while (*id != '\0') {
			*id = tolower(*id);
			id++;
		}

		if (c && key && c->link_def_hash) {
			HASH_FIND_STR(c->link_def_hash, key, l);
		}

		if (!l) {
			// If `FOO BAR` didn't work, try `foo bar` as a backup
			id = html_id_from_text(key, strlen(key), true);

			if (c && id && c->link_def_hash) {
				HASH_FIND_STR(c->link_def_hash, id, l);
			}

			free(id);
		}
	}

	return l;
}


int read_ctx_store_meta(read_ctx * c, meta * m) {
	if (c && m) {
		meta * temp;

		// Store in hash using key
		if (m->key && m->key[0] != '\0') {
			HASH_FIND_STR(c->meta_hash, m->key, temp);

			// Don't replace existing meta with same key
			if (!temp) {
				HASH_ADD_KEYPTR(hh, c->meta_hash, m->key, strlen(m->key), m);

				// Handle special metadata instances
				if (strcmp(m->key, "baseheaderlevel") == 0) {
					c->base_header_level = atoi(m->value);
				} else if (strcmp(m->key, "epubheaderlevel") == 0) {
					c->epub_header_level = atoi(m->value);
				} else if (strcmp(m->key, "htmlheaderlevel") == 0) {
					c->html_header_level = atoi(m->value);
				} else if (strcmp(m->key, "beamerheaderlevel") == 0) {
					c->beamer_header_level = atoi(m->value);
				} else if (strcmp(m->key, "latexheaderlevel") == 0) {
					c->latex_header_level = atoi(m->value);
				} else if (strcmp(m->key, "language") == 0) {
					if (strncmp(m->value, "de", 2) == 0) {
						c->language = LANGUAGE_DE;

						if (c->quotes_language != QUOTES_GERMAN_GUILLEMETS) {
							c->quotes_language = QUOTES_GERMAN;
						}
					} else if (strncmp(m->value, "es", 2) == 0) {
						c->language = LANGUAGE_ES;
						c->quotes_language = QUOTES_SPANISH;
					} else if (strncmp(m->value, "fr", 2) == 0) {
						c->language = LANGUAGE_FR;
						c->quotes_language = QUOTES_FRENCH;
					} else if (strncmp(m->value, "he", 2) == 0) {
						c->language = LANGUAGE_HE;
						c->quotes_language = QUOTES_ENGLISH;
					} else if (strncmp(m->value, "nl", 2) == 0) {
						c->language = LANGUAGE_NL;
						c->quotes_language = QUOTES_DUTCH;
					} else if (strncmp(m->value, "sv", 2) == 0) {
						c->language = LANGUAGE_SV;
						c->quotes_language = QUOTES_SWEDISH;
					} else {
						c->language = LANGUAGE_EN;
						c->quotes_language = QUOTES_ENGLISH;
					}
				} else if (strcmp(m->key, "quoteslanguage") == 0) {
					if ((strncmp(m->value, "dutch", 5) == 0) ||
							(strncmp(m->value, "nl", 2) == 0)) {
						c->quotes_language = QUOTES_DUTCH;
					} else if ((strncmp(m->value, "french", 6) == 0) ||
							   (strncmp(m->value, "fr", 2) == 0)) {
						c->quotes_language = QUOTES_FRENCH;
					} else if (strncmp(m->value, "germanguillemets", 16) == 0) {
						c->quotes_language = QUOTES_GERMAN_GUILLEMETS;
					} else if ((strncmp(m->value, "german", 6) == 0) ||
							   (strncmp(m->value, "de", 2) == 0)) {
						c->quotes_language = QUOTES_GERMAN;
					} else if ((strncmp(m->value, "spanish", 7) == 0) ||
							   (strncmp(m->value, "es", 2) == 0)) {
						c->quotes_language = QUOTES_SPANISH;
					} else if ((strncmp(m->value, "swedish", 7) == 0) ||
							   (strncmp(m->value, "sv", 2) == 0)) {
						c->quotes_language = QUOTES_SWEDISH;
					} else {
						c->quotes_language = QUOTES_ENGLISH;
					}
				}

				return 1;
			} else {
				meta_free(m);
			}
		} else {
			meta_free(m);
		}
	}

	return 0;
}


meta * read_ctx_get_meta(read_ctx * c, char * key) {
	meta * m = NULL;

	if (c && key && c->meta_hash) {
		HASH_FIND_STR(c->meta_hash, key, m);
	}

	return m;
}


void read_ctx_store_tag(read_ctx * c, const char * key, size_t tag_len) {
	if (c && key) {
		if (key[0] == '#') {
			key++;
			tag_len--;
		}

		if (tag_len > 0) {
			tag * temp;

			HASH_FIND(hh, c->tag_hash, key, tag_len, temp);

			// Don't replace existing tag with same key
			if (!temp) {
				tag * tt = malloc(sizeof(tag));
				tt->key = my_strndup(key, tag_len);
				HASH_ADD_KEYPTR(hh, c->tag_hash, tt->key, tag_len, tt);
			}
		}
	}
}


tag * read_ctx_get_tag(read_ctx * c, char * key) {
	tag * t = NULL;

	if (c && key && c->tag_hash) {
		HASH_FIND_STR(c->tag_hash, key, t);
	}

	return t;
}


int read_ctx_store_cite(read_ctx * c, endnote_def * e) {
	if (c && e) {
		endnote_def * temp;

		if (e->key && e->key[0] != '\0') {
			HASH_FIND_STR(c->cite_def_hash, e->key, temp);

			if (!temp) {
				HASH_ADD_KEYPTR(hh, c->cite_def_hash, e->key, strlen(e->key), e);
				return 0;
			} else {
				endnote_def_free(e);
			}
		} else {
			endnote_def_free(e);
		}
	}

	return 1;
}


int read_ctx_store_glos(read_ctx * c, endnote_def * e) {
	if (c && e) {
		endnote_def * temp;

		if (e->key && e->key[0] != '\0') {
			HASH_FIND_STR(c->glos_def_hash, e->key, temp);

			if (!temp) {
				HASH_ADD_KEYPTR(hh, c->glos_def_hash, e->key, strlen(e->key), e);

				return 0;
			} else {
				endnote_def_free(e);
			}
		} else {
			endnote_def_free(e);
		}
	}

	return 1;
}


int read_ctx_store_note(read_ctx * c, endnote_def * e) {
	if (c && e) {
		endnote_def * temp;

		if (e->key && e->key[0] != '\0') {
			HASH_FIND_STR(c->note_def_hash, e->key, temp);

			if (!temp) {
				HASH_ADD_KEYPTR(hh, c->note_def_hash, e->key, strlen(e->key), e);
				return 0;
			} else {
				endnote_def_free(e);
			}
		} else {
			endnote_def_free(e);
		}
	}

	return 1;
}


endnote_def * read_ctx_get_cite(read_ctx * c, char * key) {
	if (key == NULL) {
		return NULL;
	}

	endnote_def * e = NULL;

	if (c && c->cite_def_hash) {
		HASH_FIND_STR(c->cite_def_hash, key, e);

		if (e) {
			e->citet = false;
		}
	}

	if (!e && strlen(key) > 1) {
		// If `#foo;` didn't work, try `#foo` as a backup (e.g. citet vs citep)
		char * id = my_strndup(key, strlen(key));

		if (id[strlen(id) - 1] == ';') {
			id[strlen(id) - 1] = '\0';

			if (c && id && c->cite_def_hash) {
				HASH_FIND_STR(c->cite_def_hash, id, e);
			}

			if (e) {
				e->citet = true;
			}
		}

		free(id);
	}

	return e;
}


endnote_def * read_ctx_get_glos(read_ctx * c, char * key) {
	endnote_def * e = NULL;

	if (c && key && c->glos_def_hash) {
		HASH_FIND_STR(c->glos_def_hash, key, e);
	}

	return e;
}


endnote_def * read_ctx_get_note(read_ctx * c, char * key) {
	endnote_def * e = NULL;

	if (c && key && c->note_def_hash) {
		HASH_FIND_STR(c->note_def_hash, key, e);
	}

	return e;
}


int read_ctx_get_header_level(read_ctx * c, int format) {
	int r = 0;

	if (c->base_header_level != MMD_HEADER_LEVEL_DISABLED) {
		r = c->base_header_level - 1;
	}

	switch (format) {
		case FORMAT_EPUB:
			if (c->epub_header_level != MMD_HEADER_LEVEL_DISABLED) {
				r = c->epub_header_level - 1;
			}

			break;

		case FORMAT_HTML:
			if (c->html_header_level != MMD_HEADER_LEVEL_DISABLED) {
				r = c->html_header_level - 1;
			}

			break;

		case FORMAT_BEAMER:
		case FORMAT_LTX_TALK:
			if (c->beamer_header_level != MMD_HEADER_LEVEL_DISABLED) {
				r = c->beamer_header_level - 1;
			} else if (c->latex_header_level != MMD_HEADER_LEVEL_DISABLED) {
				r = c->latex_header_level - 1;
			}

			break;

		case FORMAT_LATEX:
			if (c->latex_header_level != MMD_HEADER_LEVEL_DISABLED) {
				r = c->latex_header_level - 1;
			}

			break;
	}

	return r;
}


asset * read_ctx_get_asset(read_ctx * c, char * url) {
	asset * a = NULL;

	HASH_FIND_STR(c->asset_hash, url, a);

	return a;
}


static asset * asset_new(char * url, size_t url_len, enum media_type type, const char * id) {
	asset * a = malloc(sizeof(asset));

	if (a) {
		a->url = my_strndup(url, url_len);
		a->uuid = uuid_new();

		// EPUB ids require first character to be a letter
		if (id) {
			a->id = my_strdup(id);
		} else {
			a->id = NULL;

			while (a->uuid[0] >= '0' && a->uuid[0] <= '9') {
				free(a->uuid);
				a->uuid = uuid_new();
			}
		}

		a->stored = 0;
		a->type = type;
		a->data = NULL;
		a->len = 0;
	}

	return a;
}


asset * read_ctx_store_asset(read_ctx * c, char * url, size_t url_len, uint32_t options, const char * source_path, const char * id) {
	if (c && url && url_len) {
		asset * a = read_ctx_get_asset(c, url);

		if (!a) {
			// Asset not found - create new one
			enum media_type type = 0;

			char * extension = &url[url_len - 1];

			while (extension > url && extension[0] != '.') {
				extension--;
			}

			if (!strncmp(extension, ".css", 4)) {
				type = textCSS;
			} else if (!strncmp(extension, ".png", 4)) {
				type = imagePNG;
			} else if (!strncmp(extension, ".jpg", 4)) {
				type = imageJPEG;
			} else if (!strncmp(extension, ".jpeg", 4)) {
				type = imageJPEG;
			} else if (!strncmp(extension, ".svg", 4)) {
				type = imageSVG;
			}

			a = asset_new(url, url_len, type, id);
			HASH_ADD_KEYPTR(hh, c->asset_hash, a->url, url_len, a);
		}

		if (options & (MMD_OPTION_EMBED_ASSETS | MMD_OPTION_STORE_ASSETS | MMD_OPTION_DOWNLOAD_ASSETS)) {
			asset_store_data(a, options, source_path, c);
		}

		return a;
	} else {
		return NULL;
	}
}


static char * media_ext[] = {
	[textCSS] = "css",
	[imageJPEG] = "jpg",
	[imagePNG] = "png",
	[imageSVG] = "svg",
};


char * media_extension(enum media_type type) {
	return media_ext[type];
}


file_path * read_ctx_get_failed_file(read_ctx * c, const char * path) {
	file_path * f = NULL;

	HASH_FIND_STR(c->failed_file_hash, path, f);

	return f;
}


static file_path * file_path_new(const char * path) {
	file_path * f = malloc(sizeof(file_path));

	if (f) {
		f->path = my_strdup(path);
	}

	return f;
}


void read_ctx_store_failed_file(read_ctx * c, const char * path) {
	if (c && path) {
		file_path * f = read_ctx_get_failed_file(c, path);

		if (!f) {
			// File path not found, store it
			f = file_path_new(path);
			HASH_ADD_KEYPTR(hh, c->failed_file_hash, f->path, strlen(f->path), f);
		}
	}
}


file_path * read_ctx_get_file_path(read_ctx * c, const char * path) {
	file_path * f = NULL;

	HASH_FIND_STR(c->transclusion_hash, path, f);

	return f;
}


file_path * read_ctx_store_file_path(read_ctx * c, const char * path) {
	if (c && path) {
		file_path * f = read_ctx_get_file_path(c, path);

		if (!f) {
			f = file_path_new(path);
			HASH_ADD_KEYPTR(hh, c->transclusion_hash, f->path, strlen(f->path), f);
		}

		return f;
	} else {
		return NULL;
	}
}
