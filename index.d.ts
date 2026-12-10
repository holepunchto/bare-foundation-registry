/**
 * The symbol that a wrapper uses to give its tag. All addons that use this module share it, as
 * `Symbol.for('bare.foundation.tag')`.
 */
export const tag: unique symbol

/**
 * The symbol that a wrapper uses to give out a handle to its Foundation object. All addons that use this
 * module share it, as `Symbol.for('bare.foundation.handle')`.
 */
export const handle: unique symbol

/**
 * The symbol of the static method that a wrapper class of one addon offers other addons, so they
 * can give JavaScript its wrappers for objects they return. The method takes a handle and returns
 * the wrapper. All addons that use this module share it, as `Symbol.for('bare.foundation.from')`.
 */
export const from: unique symbol

/** A wrapper class that other addons may return objects of. */
export interface WrapperClass<T extends Wrapper = Wrapper> {
  [from](handle: Handle): T
}

/** A Foundation object on its way from one addon to another. Only native code can read it. */
export interface Handle {}

/** A wrapper that other addons may adopt. Where it keeps its tag is up to the addon. */
export interface Wrapper {
  readonly [tag]: number
  readonly [handle]: Handle
}

/** The JavaScript object of an addon that exports the functions of `registry.h`. */
export interface Binding {
  /**
   * Return a token that keeps the Foundation object alive until the token is garbage collected. A tag
   * can be claimed more than once, and the object stays alive until every token is gone.
   */
  claim(tag: number, wrapper: object): object

  /**
   * Return the first wrapper of `tag` that is still alive, or `null` if there is none. A tag
   * the registry does not know is not an error.
   */
  wrapper(tag: number): object | null

  /** Return a handle that another addon can adopt. */
  handle(tag: number): Handle

  /** Return a tag for the Foundation object in `handle`. */
  adopt(handle: Handle): number

  /** Return the number of Foundation objects in the registry. Useful for finding leaks in tests. */
  registrySize(): number
}

/**
 * Return the tag of `object` in the registry of `binding`. If `object` belongs to another
 * addon, take its handle and adopt it into the registry of `binding` first.
 * @throws A `TypeError` when `object` is neither an object nor `null`, or has no handle. The
 * message names it `name`.
 */
export function adopt(binding: Binding, object: Wrapper, name?: string): number
export function adopt(binding: Binding, object: null, name?: string): null

/**
 * Return the wrapper of `tag` in the registry of `binding`, for an object that belongs to
 * another addon. If there is none yet, make one with `Class` from that addon, and claim it, so
 * that `binding` hands it back from now on.
 */
export function wrap<T extends Wrapper>(binding: Binding, tag: number, Class: WrapperClass<T>): T
export function wrap(binding: Binding, tag: null, Class: WrapperClass): null

/**
 * A value that crosses into Foundation. A `URL` becomes an `NSURL`, an array an `NSArray`, a plain
 * object an `NSDictionary`, `null` an `NSNull`, and a wrapper from any addon its object.
 */
export type Value = string | number | boolean | null | URL | Wrapper | Value[] | Dictionary

/** An `NSDictionary` with string keys. */
export interface Dictionary {
  [key: string]: Value
}

/** A value encoded for `values.h`. Only native code can read it. */
export interface Encoded {}

/**
 * Encode `value` for `bare_foundation_read_value()` of `values.h`, as its kind and a payload. Pass
 * both to native code, such as by spreading them into the arguments. A wrapper is adopted into the
 * registry of `binding`.
 * @throws A `TypeError`, naming `name`, for a value that does not cross.
 */
export function toValue(
  binding: Binding,
  value: Value,
  name: string
): readonly [kind: number, payload: unknown]

/**
 * Encode `object` for `bare_foundation_read_dictionary()` of `values.h`.
 * @throws A `TypeError`, naming `name`, when `object` is not a plain object or holds a value that
 * does not cross.
 */
export function toDictionary(binding: Binding, object: Dictionary, name: string): Encoded

/** Encode `object` for `bare_foundation_read_nullable_dictionary()` of `values.h`. */
export function toNullableDictionary(
  binding: Binding,
  object: Dictionary | null,
  name: string
): Encoded | null
