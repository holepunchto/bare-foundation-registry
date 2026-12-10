# bare-foundation-registry

Keep track of the Foundation objects that a Bare addon gives to JavaScript, and pass them from one addon to another.

An addon does not give JavaScript a pointer to an object. It gives it a number, called a tag. The registry remembers which object each tag stands for and which JavaScript object wraps it, and it keeps the object alive for as long as that wrapper is alive.

Every addon has its own registry, so a tag only means something to the addon that made it. To pass an object to another addon, you turn it into a handle, and the other addon adopts the handle into its own registry.

The module has two parts: `registry.h` and `values.h` for the native code of an addon, and a JavaScript module for its JavaScript code.

```
npm i bare-foundation-registry
```

## Usage

### Setting up an addon

Add the header to the include path of the addon in `CMakeLists.txt`:

```cmake
target_include_directories(
  ${my_addon}
  PRIVATE
    node_modules/bare-foundation-registry/lib
)
```

Create a registry when the addon loads, and pass it as the data pointer of every function the addon exports. Export the five functions of the registry next to your own:

```objc
#import "registry.h"

static js_value_t *
my_addon_exports(js_env_t *env, js_value_t *exports) {
  int err;

  bare_foundation_registry_t *registry = bare_foundation_registry_create(env, exports);

#define V(name, fn) \
  { \
    js_value_t *val; \
    err = js_create_function(env, name, -1, fn, registry, &val); \
    assert(err == 0); \
    err = js_set_named_property(env, exports, name, val); \
    assert(err == 0); \
  }

  V("claim", bare_foundation_claim)
  V("wrapper", bare_foundation_wrapper)
  V("handle", bare_foundation_handle)
  V("adopt", bare_foundation_adopt)
  V("registrySize", bare_foundation_registry_size)

  // Your own functions go here

#undef V

  return exports;
}
```

### Giving Foundation objects to JavaScript

Your functions get the registry back from their data pointer. Give an object a tag before you return it, and turn a tag back into an object when JavaScript passes one in:

```objc
#import <js.h>
#import <AppKit/AppKit.h>

#import "registry.h"

static js_value_t *
my_addon_red(js_env_t *env, js_callback_info_t *info) {
  int err;

  bare_foundation_registry_t *registry;
  err = js_get_callback_info(env, info, NULL, NULL, NULL, (void **) &registry);
  assert(err == 0);

  return bare_foundation_bridge(env, registry, [NSColor redColor]);
}

static js_value_t *
my_addon_set_background(js_env_t *env, js_callback_info_t *info) {
  int err;

  size_t argc = 2;
  js_value_t *argv[2];

  bare_foundation_registry_t *registry;
  err = js_get_callback_info(env, info, &argc, argv, NULL, (void **) &registry);
  assert(err == 0);

  void *box;
  err = bare_foundation_read_type(env, registry, argv[0], "box", [NSBox class], &box);
  if (err < 0) return NULL;

  void *color;
  err = bare_foundation_read_type(env, registry, argv[1], "color", [NSColor class], &color);
  if (err < 0) return NULL;

  ((__bridge NSBox *) box).fillColor = (__bridge NSColor *) color;

  return NULL;
}
```

### Wrapping Foundation objects in JavaScript

On the JavaScript side, wrap each tag in an object and claim it. Claiming tells the registry which object wraps the tag, and returns a token that keeps the object alive until the wrapper is garbage collected.

The wrapper gives its tag to the registry through the `registry.tag` symbol. Where it keeps the tag is up to you:

```js
const binding = require('./binding')
const registry = require('bare-foundation-registry')

class Label {
  constructor(tag) {
    this._tag = tag
    this._token = binding.claim(tag, this)
  }

  get [registry.tag]() {
    return this._tag
  }
}
```

When the addon returns a tag that JavaScript has seen before, reuse the wrapper it already has:

```js
function wrap(tag) {
  if (tag === null) return null

  return binding.wrapper(tag) || new Label(tag)
}
```

### Passing Foundation objects between addons

A wrapper that other addons may use also gives out a handle through the `registry.handle` symbol. A handle carries the object itself rather than a tag, so another addon can take it into its own registry:

```js
class Label {
  // ...

  get [registry.handle]() {
    return binding.handle(this._tag)
  }
}
```

An addon that takes an object from JavaScript adopts it before it passes it to native code. Adopting returns a tag in its own registry, whichever addon the object came from:

```js
const binding = require('./binding')
const registry = require('bare-foundation-registry')

class Box {
  set child(child) {
    binding.boxSetChild(this._tag, registry.adopt(binding, child))
  }
}
```

An addon that returns an object of another addon gives JavaScript the wrapper class of that addon. The class takes a handle through the `registry.from` symbol and returns its wrapper:

```js
const registry = require('bare-foundation-registry')

class Label {
  // ...

  static [registry.from](handle) {
    return wrap(binding.adopt(handle))
  }
}
```

The other addon wraps the tag it got from native code with that class. The wrapper is claimed in its own registry too, so it gets the same wrapper back the next time:

```js
const { Label } = require('label-addon')

class Box {
  get child() {
    return registry.wrap(binding, binding.boxChild(this._tag), Label)
  }
}
```

### Passing values

A value that goes into an `NSDictionary` or an `NSArray`, such as the user info of a notification, crosses the way it does in `bare-foundation`. A string, number or boolean crosses as itself, `null` as `NSNull`, a `URL` as an `NSURL`, an array as an `NSArray`, a plain object as an `NSDictionary`, and a wrapper from any addon as its object. Any other value throws a `TypeError`. JavaScript encodes the value for the registry of the addon:

```js
const binding = require('./binding')
const registry = require('bare-foundation-registry')

class Box {
  set userInfo(userInfo) {
    binding.boxSetUserInfo(this._tag, registry.toNullableDictionary(binding, userInfo, 'userInfo'))
  }
}
```

Native code reads it with `values.h`:

```objc
#import "values.h"

NSDictionary *user_info;
if (bare_foundation_read_nullable_dictionary(env, registry, argv[1], &user_info) < 0) return NULL;
```

A single value, such as the value of one attribute, crosses as two arguments, its kind and a payload. `toValue()` returns both, and native code reads them with `bare_foundation_read_value()`:

```js
class Box {
  setValue(key, value) {
    binding.boxSetValue(this._tag, key, ...registry.toValue(binding, value, key))
  }
}
```

```objc
id value;
if (bare_foundation_read_value(env, registry, argv[2], argv[3], "value", &value) < 0) return NULL;
```

A value goes back the other way with `bare_foundation_from_value()` or `bare_foundation_from_dictionary()`. Each takes a JavaScript function that it calls with the tag of an object that is not a string, number, boolean, URL, array, dictionary or struct, and that returns its wrapper:

```js
class Box {
  get userInfo() {
    return binding.boxUserInfo(this._tag, (tag) => registry.wrap(binding, tag, FoundationObject))
  }
}
```

A string comes in with `bare_foundation_to_string()`, which takes a value that you have checked is a string, and goes back with `bare_foundation_from_string()`, which gives `null` for `nil`. Both copy the string as UTF-16, so they also work for a string that holds an unpaired surrogate or a NUL.

## License

Apache-2.0
