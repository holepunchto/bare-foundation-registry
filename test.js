const test = require('brittle')
const registry = require('.')

// A binding with the registry functions of `registry.h`, so that the
// JavaScript side can be tested without an addon. A handle carries the object
// itself, as a native one does.
function addon() {
  const objects = []
  const wrappers = new Map()

  return {
    tag(object) {
      let tag = objects.indexOf(object)
      if (tag === -1) tag = objects.push(object) - 1
      return tag
    },
    claim(tag, wrapper) {
      if (!wrappers.has(tag)) wrappers.set(tag, wrapper)
      return {}
    },
    wrapper(tag) {
      return wrappers.get(tag) || null
    },
    handle(tag) {
      return { object: objects[tag] }
    },
    adopt(handle) {
      return this.tag(handle.object)
    },
    registrySize() {
      return objects.length
    }
  }
}

function wrapperClass(binding) {
  return class Wrapper {
    constructor(tag) {
      this._tag = tag
      this._token = binding.claim(tag, this)
    }

    get [registry.tag]() {
      return this._tag
    }

    get [registry.handle]() {
      return binding.handle(this._tag)
    }

    static [registry.from](handle) {
      const tag = binding.adopt(handle)

      return binding.wrapper(tag) || new Wrapper(tag)
    }
  }
}

test('an object of another addon is wrapped by its class', (t) => {
  const owner = addon()
  const other = addon()
  const Wrapper = wrapperClass(owner)

  const object = {}
  const tag = other.tag(object)

  const wrapper = registry.wrap(other, tag, Wrapper)

  t.ok(wrapper instanceof Wrapper, 'a wrapper of the owner')
  t.is(owner.handle(wrapper[registry.tag]).object, object, 'of the same object')
  t.is(registry.wrap(other, tag, Wrapper), wrapper, 'the same wrapper again')
  t.is(registry.adopt(other, wrapper), tag, 'with the tag it came with')
})

test('an object already wrapped by its owner keeps its wrapper', (t) => {
  const owner = addon()
  const other = addon()
  const Wrapper = wrapperClass(owner)

  const object = {}
  const wrapper = new Wrapper(owner.tag(object))

  t.is(registry.wrap(other, other.tag(object), Wrapper), wrapper)
})

test('a value that does not cross throws, naming where it was', (t) => {
  const binding = addon()

  t.exception.all(() => registry.toValue(binding, new Date(), 'date'), /'date'/)
  t.exception.all(
    () => registry.toDictionary(binding, { nested: { when: new Date() } }, 'info'),
    /'when'/
  )
  t.exception.all(() => registry.toDictionary(binding, [], 'info'), /'info'/)
  t.exception.all(() => registry.toNullableDictionary(binding, 5, 'info'), TypeError)
  t.is(registry.toNullableDictionary(binding, null, 'info'), null)
})

test('only null stands for nil', (t) => {
  const binding = addon()

  t.is(registry.adopt(binding, null), null)
  t.exception.all(() => registry.adopt(binding, undefined, 'view'), /'view'/)
})
