const tag = (exports.tag = Symbol.for('bare.foundation.tag'))
const handle = (exports.handle = Symbol.for('bare.foundation.handle'))
const from = (exports.from = Symbol.for('bare.foundation.from'))

const adopted = Symbol('bare.foundation.adopted')

exports.adopt = function adopt(binding, object, name = 'object') {
  if (object === null) return null

  if (typeof object !== 'object') {
    throw new TypeError(`Expected an object or null for '${name}'`)
  }

  // Objects from other addons have a tag too, but it means something else
  // there. The tag is only ours if our registry maps it back to this object.
  const existingTag = object[tag]

  if (typeof existingTag === 'number' && binding.wrapper(existingTag) === object) return existingTag

  const existing = object[adopted]

  if (existing !== undefined && existing.binding === binding) return existing.tag

  const carrier = object[handle]

  if (carrier === undefined) {
    throw new TypeError('Object does not implement the Foundation handle protocol')
  }

  const adoptedTag = binding.adopt(carrier)

  // Claiming keeps the object alive for as long as the foreign wrapper, and
  // makes our addon hand back that wrapper rather than making a new one.
  const token = binding.claim(adoptedTag, object)

  Object.defineProperty(object, adopted, {
    value: { binding, tag: adoptedTag, token },
    configurable: true
  })

  return adoptedTag
}

exports.wrap = function wrap(binding, tag, Class) {
  if (tag === null) return null

  const existing = binding.wrapper(tag)

  if (existing !== null) return existing

  const object = Class[from](binding.handle(tag))

  // As for an adopted object, claiming makes our addon hand back this wrapper
  // from now on.
  const token = binding.claim(tag, object)

  Object.defineProperty(object, adopted, {
    value: { binding, tag, token },
    configurable: true
  })

  return object
}

// The kinds of value that `values.h` tells apart.
const VALUE = 0
const OBJECT = 1
const URL_KIND = 2
const ARRAY = 3
const DICTIONARY = 4

// A value crosses as its kind and a payload. A wrapper from any addon crosses
// as its object, adopted into the registry of `binding`, a `URL` as an `NSURL`,
// an array as an `NSArray` and a plain object as an `NSDictionary`.
exports.toValue = function toValue(binding, value, name) {
  if (
    value === null ||
    typeof value === 'string' ||
    typeof value === 'number' ||
    typeof value === 'boolean'
  ) {
    return [VALUE, value]
  }

  if (typeof value === 'object') {
    if (value instanceof URL) return [URL_KIND, value.href]

    if (Array.isArray(value)) {
      return [ARRAY, value.map((element) => toValue(binding, element, name))]
    }

    if (handle in value) return [OBJECT, exports.adopt(binding, value)]

    if (isPlainObject(value)) return [DICTIONARY, toDictionary(binding, value, name)]
  }

  throw new TypeError(
    `Expected a string, number, boolean, null, URL, array, plain object or wrapper for '${name}'`
  )
}

// A dictionary crosses as `[key, kind, payload]` entries.
exports.toDictionary = function toDictionary(binding, object, name) {
  if (typeof object !== 'object' || object === null || !isPlainObject(object)) {
    throw new TypeError(`Expected a plain object for '${name}'`)
  }

  return Object.entries(object).map(([key, value]) => [key, ...toValue(binding, value, key)])
}

exports.toNullableDictionary = function toNullableDictionary(binding, object, name) {
  return object === null ? null : toDictionary(binding, object, name)
}

const { toValue, toDictionary } = exports

function isPlainObject(value) {
  const prototype = Object.getPrototypeOf(value)

  return prototype === Object.prototype || prototype === null
}
