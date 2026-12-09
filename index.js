const tag = (exports.tag = Symbol.for('bare.foundation.tag'))
const handle = (exports.handle = Symbol.for('bare.foundation.handle'))
const from = (exports.from = Symbol.for('bare.foundation.from'))

const adopted = Symbol('bare.foundation.adopted')

exports.adopt = function adopt(binding, object) {
  if (object === null || object === undefined) return null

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
