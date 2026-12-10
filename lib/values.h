#pragma once

#import <assert.h>
#import <js.h>
#import <stdlib.h>
#import <string.h>

#import <Foundation/Foundation.h>

#import "registry.h"

// The kinds of value that `toValue()` of `index.js` encodes.
enum {
  bare_foundation__kind_value = 0,
  bare_foundation__kind_object = 1,
  bare_foundation__kind_url = 2,
  bare_foundation__kind_array = 3,
  bare_foundation__kind_dictionary = 4,
};

// A JavaScript string as an `NSString`, which the caller must have checked is a
// string. It crosses as UTF-16, so an unpaired surrogate and a NUL stay as
// they are.
static NSString *
bare_foundation_to_string(js_env_t *env, js_value_t *value) {
  int err;

  size_t len;
  err = js_get_value_string_utf16le(env, value, NULL, 0, &len);
  assert(err == 0);

  unichar *data = malloc(MAX(len, 1) * sizeof(unichar));

  err = js_get_value_string_utf16le(env, value, (utf16_t *) data, len, NULL);
  assert(err == 0);

  return [[[NSString alloc] initWithCharactersNoCopy:data length:len freeWhenDone:YES] autorelease];
}

static int
bare_foundation__values_read_string(js_env_t *env, js_value_t *value, const char *name, NSString **result) {
  int err;

  js_value_type_t type;
  err = js_typeof(env, value, &type);
  assert(err == 0);

  if (type != js_string) {
    err = js_throw_type_errorf(env, NULL, "Expected a string for '%s'", name);
    assert(err == 0);

    return -1;
  }

  *result = bare_foundation_to_string(env, value);

  return 0;
}

// A string as a JavaScript string, or `null` for `nil`. It crosses as UTF-16,
// as `UTF8String` is `NULL` for a string that holds an unpaired surrogate.
static js_value_t *
bare_foundation_from_string(js_env_t *env, NSString *string) {
  int err;

  js_value_t *result;

  if (string == nil) {
    err = js_get_null(env, &result);
    assert(err == 0);

    return result;
  }

  NSUInteger len = string.length;

  unichar *data = malloc(MAX(len, 1) * sizeof(unichar));

  [string getCharacters:data range:NSMakeRange(0, len)];

  err = js_create_string_utf16le(env, (const utf16_t *) data, len, &result);
  assert(err == 0);

  free(data);

  return result;
}

static int
bare_foundation_read_dictionary(js_env_t *env, bare_foundation_registry_t *registry, js_value_t *value, NSDictionary<NSString *, id> **result);

// Read a value that `toValue()` encoded as `kind` and `payload`. An object is
// its tag in `registry`, a URL its string, an array its encoded elements, and
// a dictionary its `[key, kind, payload]` entries. A string, number, boolean
// or `null` is its payload.
static int
bare_foundation_read_value(js_env_t *env, bare_foundation_registry_t *registry, js_value_t *kind, js_value_t *payload, const char *name, id *result) {
  int err;

  int32_t type;
  err = js_get_value_int32(env, kind, &type);
  assert(err == 0);

  switch (type) {
  case bare_foundation__kind_object: {
    void *object;
    err = bare_foundation_read_tag(env, registry, payload, name, &object);
    if (err < 0) return err;

    *result = (__bridge id) object;

    return 0;
  }

  case bare_foundation__kind_url: {
    NSString *string;
    err = bare_foundation__values_read_string(env, payload, name, &string);
    if (err < 0) return err;

    NSURL *url = [NSURL URLWithString:string];

    // Foundation parses fewer URLs than `URL` does before macOS 14 and iOS 17.
    if (url == nil) {
      err = js_throw_type_errorf(env, NULL, "Foundation cannot parse the URL for '%s'", name);
      assert(err == 0);

      return -1;
    }

    *result = url;

    return 0;
  }

  case bare_foundation__kind_array: {
    uint32_t len;
    err = js_get_array_length(env, payload, &len);
    assert(err == 0);

    NSMutableArray *array = [NSMutableArray arrayWithCapacity:len];

    for (uint32_t i = 0; i < len; i++) {
      js_value_t *element, *element_kind, *element_payload;
      err = js_get_element(env, payload, i, &element);
      assert(err == 0);
      err = js_get_element(env, element, 0, &element_kind);
      assert(err == 0);
      err = js_get_element(env, element, 1, &element_payload);
      assert(err == 0);

      id value;
      err = bare_foundation_read_value(env, registry, element_kind, element_payload, name, &value);
      if (err < 0) return err;

      [array addObject:value];
    }

    *result = array;

    return 0;
  }

  case bare_foundation__kind_dictionary:
    return bare_foundation_read_dictionary(env, registry, payload, result);
  }

  js_value_type_t t;
  err = js_typeof(env, payload, &t);
  assert(err == 0);

  if (t == js_string) {
    *result = bare_foundation_to_string(env, payload);
  } else if (t == js_number) {
    double number;
    err = js_get_value_double(env, payload, &number);
    assert(err == 0);

    *result = @(number);
  } else if (t == js_boolean) {
    bool flag;
    err = js_get_value_bool(env, payload, &flag);
    assert(err == 0);

    *result = @(flag);
  } else if (t == js_null) {
    *result = [NSNull null];
  } else {
    err = js_throw_type_errorf(env, NULL, "Expected a string, number, boolean, null, URL, array, plain object or wrapper for '%s'", name);
    assert(err == 0);

    return -1;
  }

  return 0;
}

// Read a dictionary that `toDictionary()` encoded.
static int
bare_foundation_read_dictionary(js_env_t *env, bare_foundation_registry_t *registry, js_value_t *value, NSDictionary<NSString *, id> **result) {
  int err;

  uint32_t len;
  err = js_get_array_length(env, value, &len);
  assert(err == 0);

  NSMutableDictionary<NSString *, id> *dictionary = [NSMutableDictionary dictionaryWithCapacity:len];

  for (uint32_t i = 0; i < len; i++) {
    js_value_t *entry, *key, *kind, *payload;
    err = js_get_element(env, value, i, &entry);
    assert(err == 0);
    err = js_get_element(env, entry, 0, &key);
    assert(err == 0);
    err = js_get_element(env, entry, 1, &kind);
    assert(err == 0);
    err = js_get_element(env, entry, 2, &payload);
    assert(err == 0);

    NSString *name;
    err = bare_foundation__values_read_string(env, key, "key", &name);
    if (err < 0) return err;

    id element;
    err = bare_foundation_read_value(env, registry, kind, payload, name.UTF8String ?: "", &element);
    if (err < 0) return err;

    dictionary[name] = element;
  }

  *result = dictionary;

  return 0;
}

// Read a dictionary that `toNullableDictionary()` encoded, which is `nil` for
// `null`.
static int
bare_foundation_read_nullable_dictionary(js_env_t *env, bare_foundation_registry_t *registry, js_value_t *value, NSDictionary<NSString *, id> **result) {
  int err;

  js_value_type_t type;
  err = js_typeof(env, value, &type);
  assert(err == 0);

  if (type == js_null) {
    *result = nil;

    return 0;
  }

  return bare_foundation_read_dictionary(env, registry, value, result);
}

static js_value_t *
bare_foundation__values_from_numbers(js_env_t *env, const char *names[], const double values[], size_t len) {
  int err;

  js_value_t *result;
  err = js_create_object(env, &result);
  assert(err == 0);

  for (size_t i = 0; i < len; i++) {
    js_value_t *value;
    err = js_create_double(env, values[i], &value);
    assert(err == 0);

    err = js_set_named_property(env, result, names[i], value);
    assert(err == 0);
  }

  return result;
}

static js_value_t *
bare_foundation_from_dictionary(js_env_t *env, bare_foundation_registry_t *registry, NSDictionary *dictionary, js_value_t *wrap);

// A Foundation value as a JavaScript value, or `NULL` with an exception
// pending. An object that has none is passed to `wrap` as a tag in `registry`,
// and `wrap` returns its wrapper.
static js_value_t *
bare_foundation_from_value(js_env_t *env, bare_foundation_registry_t *registry, id value, js_value_t *wrap) {
  int err;

  js_value_t *result;

  if (value == nil || value == [NSNull null]) {
    err = js_get_null(env, &result);
    assert(err == 0);
  } else if ([value isKindOfClass:[NSString class]]) {
    result = bare_foundation_from_string(env, value);
  } else if ([value isKindOfClass:[NSNumber class]]) {
    if (CFGetTypeID((__bridge CFTypeRef) value) == CFBooleanGetTypeID()) {
      err = js_get_boolean(env, [value boolValue], &result);
      assert(err == 0);
    } else {
      err = js_create_double(env, [value doubleValue], &result);
      assert(err == 0);
    }
  } else if ([value isKindOfClass:[NSValue class]] && strcmp([value objCType], @encode(CGRect)) == 0) {
    CGRect rect;
    [value getValue:&rect size:sizeof(rect)];

    const char *names[] = {"x", "y", "width", "height"};
    const double values[] = {rect.origin.x, rect.origin.y, rect.size.width, rect.size.height};

    result = bare_foundation__values_from_numbers(env, names, values, 4);
  } else if ([value isKindOfClass:[NSValue class]] && strcmp([value objCType], @encode(CGPoint)) == 0) {
    CGPoint point;
    [value getValue:&point size:sizeof(point)];

    const char *names[] = {"x", "y"};
    const double values[] = {point.x, point.y};

    result = bare_foundation__values_from_numbers(env, names, values, 2);
  } else if ([value isKindOfClass:[NSValue class]] && strcmp([value objCType], @encode(CGSize)) == 0) {
    CGSize size;
    [value getValue:&size size:sizeof(size)];

    const char *names[] = {"width", "height"};
    const double values[] = {size.width, size.height};

    result = bare_foundation__values_from_numbers(env, names, values, 2);
  } else if ([value isKindOfClass:[NSValue class]] && strcmp([value objCType], @encode(NSRange)) == 0) {
    NSRange range = [value rangeValue];

    const char *names[] = {"location", "length"};
    const double values[] = {
      range.location == NSNotFound ? -1 : (double) range.location,
      range.length == NSNotFound ? -1 : (double) range.length,
    };

    result = bare_foundation__values_from_numbers(env, names, values, 2);
  } else if ([value isKindOfClass:[NSURL class]]) {
    js_value_t *global;
    err = js_get_global(env, &global);
    assert(err == 0);

    js_value_t *constructor;
    err = js_get_named_property(env, global, "URL", &constructor);
    assert(err == 0);

    js_value_t *href = bare_foundation_from_string(env, [value absoluteString]);

    err = js_new_instance(env, constructor, 1, &href, &result);
    if (err < 0) return NULL;
  } else if ([value isKindOfClass:[NSArray class]]) {
    NSArray *array = value;

    err = js_create_array_with_length(env, array.count, &result);
    assert(err == 0);

    for (NSUInteger i = 0; i < array.count; i++) {
      js_value_t *element = bare_foundation_from_value(env, registry, array[i], wrap);

      if (element == NULL) return NULL;

      err = js_set_element(env, result, (uint32_t) i, element);
      assert(err == 0);
    }
  } else if ([value isKindOfClass:[NSDictionary class]]) {
    result = bare_foundation_from_dictionary(env, registry, value, wrap);
  } else {
    js_value_t *global;
    err = js_get_global(env, &global);
    assert(err == 0);

    js_value_t *tag = bare_foundation_bridge(env, registry, value);

    err = js_call_function(env, global, wrap, 1, &tag, &result);
    if (err < 0) return NULL;
  }

  return result;
}

// A dictionary as a plain object, as for `bare_foundation_from_value()`. Keys
// that are not strings, which Foundation allows, are left out.
static js_value_t *
bare_foundation_from_dictionary(js_env_t *env, bare_foundation_registry_t *registry, NSDictionary *dictionary, js_value_t *wrap) {
  int err;

  js_value_t *result;
  err = js_create_object(env, &result);
  assert(err == 0);

  for (id key in dictionary) {
    if (![key isKindOfClass:[NSString class]]) continue;

    js_value_t *value = bare_foundation_from_value(env, registry, dictionary[key], wrap);

    if (value == NULL) return NULL;

    err = js_set_property(env, result, bare_foundation_from_string(env, key), value);
    assert(err == 0);
  }

  return result;
}
