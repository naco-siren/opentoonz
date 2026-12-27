/* What mypaint-brush.c takes from json-c, for a libmypaint compiled without
 * it: enough to compile, and no text is ever read. Brush files are read by
 * core/toonzlib/mypaintbrushfile.cpp, and mypaint_brush_from_string(), which
 * would read them with this, is not called (toonz/mypaint.h) and says that
 * the text is no brush. Written for NextToonz; nothing of json-c is in it. */
#ifndef NEXTTOONZ_NO_JSON_H
#define NEXTTOONZ_NO_JSON_H

#include <stddef.h>

#define JSON_C_MINOR_VERSION 15

typedef struct json_object json_object;
enum { json_type_object, json_type_array };

static inline json_object *json_object_new_object(void) { return NULL; }
static inline int json_object_put(json_object *o) { return (void)o, 0; }
static inline json_object *json_tokener_parse(const char *text) {
  return (void)text, (json_object *)NULL;
}
static inline int json_object_object_get_ex(json_object *o, const char *key,
                                            json_object **value) {
  (void)o, (void)key;
  if (value) *value = NULL;
  return 0;
}
static inline int json_object_is_type(json_object *o, int type) {
  return (void)o, (void)type, 0;
}
static inline int json_object_get_int(json_object *o) { return (void)o, 0; }
static inline double json_object_get_double(json_object *o) {
  return (void)o, 0.0;
}
static inline int json_object_array_length(json_object *o) {
  return (void)o, 0;
}
static inline json_object *json_object_array_get_idx(json_object *o, int i) {
  return (void)o, (void)i, (json_object *)NULL;
}
#define json_object_object_foreach(o, key, value)                              \
  char *key          = NULL;                                                   \
  json_object *value = NULL;                                                   \
  (void)(o);                                                                   \
  for (; key;)

#endif
