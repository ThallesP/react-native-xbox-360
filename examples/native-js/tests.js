const pending = [];
let passed = 0;
let failed = 0;

function report(name, error) {
  if (!error) {
    passed++;
    console.log(`PASS ${name}`);
    return;
  }
  failed++;
  console.log(`FAIL ${name}: ${error.message}`);
}

function test(name, run) {
  try {
    const outcome = run();
    if (!(outcome instanceof Promise)) return report(name);
    pending.push(outcome.then(() => report(name), (error) => report(name, error)));
  } catch (error) {
    report(name, error);
  }
}

function equal(actual, expected) {
  const actualText = JSON.stringify(actual);
  const expectedText = JSON.stringify(expected);
  if (actualText !== expectedText) throw new Error(`expected ${expectedText}, got ${actualText}`);
}

function close(actual, expected) {
  if (Math.abs(actual - expected) > Math.abs(expected) * 1e-14) throw new Error(`expected ${expected}, got ${actual}`);
}

function sleep(ms) {
  return new Promise((resolve) => setTimeout(resolve, ms));
}

function bytesOf(view) {
  return Array.from(new Uint8Array(view.buffer), (byte) => byte.toString(16).padStart(2, "0")).join("");
}

test("closures", () => {
  function counter(step) {
    let total = 0;
    return () => (total += step);
  }
  const byTwo = counter(2);
  const byTen = counter(10);
  equal([byTwo(), byTwo(), byTen(), byTwo()], [2, 4, 10, 6]);
  const readers = [];
  for (let index = 0; index < 3; index++) readers.push(() => index * index);
  equal(readers.map((read) => read()), [0, 1, 4]);
  const compose = (...steps) => (value) => steps.reduceRight((result, step) => step(result), value);
  equal(compose((x) => x + 1, (x) => x * 3)(5), 16);
});

test("classes", () => {
  class Shape {
    static count = 0;
    #sides;
    constructor(sides) {
      this.#sides = sides;
      Shape.count++;
    }
    get sides() {
      return this.#sides;
    }
    describe() {
      return `${this.constructor.name} with ${this.#sides} sides`;
    }
    static isShape(value) {
      return #sides in value;
    }
  }
  class Square extends Shape {
    constructor(size) {
      super(4);
      this.size = size;
    }
    get area() {
      return this.size ** 2;
    }
    describe() {
      return `${super.describe()} and area ${this.area}`;
    }
    *[Symbol.iterator]() {
      for (let corner = 0; corner < this.sides; corner++) yield corner;
    }
  }
  const square = new Square(3);
  equal(square.describe(), "Square with 4 sides and area 9");
  equal([...square], [0, 1, 2, 3]);
  equal([square instanceof Shape, Shape.isShape(square), Shape.isShape({}), Shape.count], [true, true, false, 1]);
  equal(Object.getOwnPropertyNames(Square.prototype).sort(), ["area", "constructor", "describe"]);
});

test("map and set", () => {
  const key = { id: 1 };
  const map = new Map([["b", 2], ["a", 1]]);
  map.set(key, "object").set(NaN, "nan").set("b", 20);
  equal([...map.keys()].map(String), ["b", "a", "[object Object]", "NaN"]);
  equal([map.get(key), map.get(NaN), map.get("b"), map.size, map.has({ id: 1 })], ["object", "nan", 20, 4, false]);
  map.delete("a");
  equal([...map.values()], [20, "object", "nan"]);
  const set = new Set([3, 1, 3, 2, 1]);
  equal([...set], [3, 1, 2]);
  equal([...new Set([1, 2, 3]).intersection(new Set([2, 3, 4]))], [2, 3]);
  equal(Object.fromEntries(Map.groupBy([1, 2, 3, 4, 5], (value) => (value % 2 ? "odd" : "even"))), { odd: [1, 3, 5], even: [2, 4] });
  const weak = new WeakMap([[key, "weak"]]);
  equal([weak.get(key), weak.has({})], ["weak", false]);
});

test("json round-trip", () => {
  const value = {
    text: "olá, 世界 🎮 \"quoted\"\n",
    numbers: [0, -1.5, 1e21, 1.7976931348623157e308, 5e-324, 0.1 + 0.2, 123456789012345680000],
    nested: { empty: {}, list: [[], [null, true, false]] },
    date: new Date(Date.UTC(2005, 10, 22, 0, 0, 0)),
  };
  const text = JSON.stringify(value);
  equal(JSON.parse(text), JSON.parse(JSON.stringify(JSON.parse(text))));
  equal(text.includes('"numbers":[0,-1.5,1e+21,1.7976931348623157e+308,5e-324,0.30000000000000004,123456789012345680000]'), true);
  equal(JSON.parse(text).date, "2005-11-22T00:00:00.000Z");
  equal(JSON.parse(text).text, value.text);
  equal(JSON.stringify({ a: [1, { b: 2 }] }, null, 2), '{\n  "a": [\n    1,\n    {\n      "b": 2\n    }\n  ]\n}');
  equal(JSON.parse('{"a":1,"b":[2,3]}', (key, entry) => (typeof entry === "number" ? entry * 2 : entry)), { a: 2, b: [4, 6] });
  equal(JSON.stringify({ skip: undefined, fn() {}, big: " " }), '{"big":" "}');
});

test("typed arrays and DataView endianness", () => {
  const view = new DataView(new ArrayBuffer(8));
  view.setUint32(0, 0x11223344);
  view.setUint32(4, 0x11223344, true);
  equal(bytesOf(view), "1122334444332211");
  equal([view.getUint16(0), view.getUint16(0, true), view.getInt32(4, true), view.getUint8(7)], [0x1122, 0x2211, 0x11223344, 0x11]);
  view.setFloat64(0, Math.PI);
  equal(bytesOf(view), "400921fb54442d18");
  equal([view.getFloat64(0), view.getFloat64(0, true) === Math.PI], [Math.PI, false]);
  view.setFloat32(0, -2.5, true);
  equal([view.getFloat32(0, true), view.getUint32(0).toString(16)], [-2.5, "20c0"]);
  view.setBigInt64(0, -2n);
  equal([bytesOf(view), view.getBigUint64(0).toString(), view.getBigInt64(0, true).toString()], ["fffffffffffffffe", "18446744073709551614", "-72057594037927937"]);

  const isBigEndian = new Uint8Array(new Uint16Array([0x0102]).buffer)[0] === 1;
  equal(isBigEndian ? "big" : "little", native.byteOrder());
  const words = new Uint32Array([0x11223344, 0xdeadbeef]);
  equal(bytesOf(words), isBigEndian ? "11223344deadbeef" : "44332211efbeadde");
  equal(new DataView(words.buffer).getUint32(4, !isBigEndian), 0xdeadbeef);
  const doubles = new Float64Array([1.5, -0]);
  equal(new DataView(doubles.buffer).getFloat64(0, !isBigEndian), 1.5);
  equal(Object.is(doubles[1], -0), true);
  const floats = new Float32Array(doubles.buffer, 0, 2);
  equal(floats[isBigEndian ? 0 : 1], 1.9375);
  const clamped = new Uint8ClampedArray([300, -5, 1.5, 2.5]);
  equal([...clamped], [255, 0, 2, 2]);
  const signed = new Int16Array(new Uint16Array([0xffff, 0x8000]).buffer);
  equal([...signed], [-1, -32768]);
  equal([...new Uint8Array([5, 1, 4]).sort()], [1, 4, 5]);
  equal([...new Int32Array([1, 2, 3, 4]).subarray(1, 3).map((entry) => entry * 10)], [20, 30]);
  equal(new Uint8Array([1, 2, 255]).toHex(), "0102ff");
  equal(new BigInt64Array([-(2n ** 63n)])[0].toString(), "-9223372036854775808");
});

test("date", () => {
  const date = new Date(Date.UTC(2024, 1, 29, 12, 34, 56, 789));
  equal(date.toISOString(), "2024-02-29T12:34:56.789Z");
  equal([date.getTime(), date.getUTCDay(), date.getUTCFullYear(), date.getUTCMonth(), date.getUTCDate()], [1709210096789, 4, 2024, 1, 29]);
  equal(Date.parse("2005-11-22T08:30:00.000+01:00"), 1132644600000);
  equal(new Date(1132644600000 + 86400000 * 366).toISOString(), "2006-11-23T07:30:00.000Z");
  equal(new Date(8.64e15 + 1).getTime(), NaN);
  equal(new Date(-1).toISOString(), "1969-12-31T23:59:59.999Z");
  equal(new Date(2038, 0, 19, 3, 14, 8).getFullYear(), 2038);
  equal(date.getTimezoneOffset(), 0);
  const now = Date.now();
  equal([now > Date.UTC(2024, 0, 1), now < Date.UTC(2100, 0, 1), new Date(now).toISOString().length], [true, true, 24]);
});

test("math", () => {
  close(Math.sin(1), 0.8414709848078965);
  close(Math.cos(1), 0.5403023058681398);
  close(Math.tan(1), 1.5574077246549023);
  close(Math.atan2(1, -1), 2.356194490192345);
  close(Math.exp(1), Math.E);
  close(Math.log(10), Math.LN10);
  close(Math.log2(1e300), 996.5784284662088);
  close(Math.pow(2, 0.5), Math.SQRT2);
  close(Math.sinh(1) + Math.cosh(1), Math.E);
  close(Math.asin(0.5) + Math.acos(0.5), Math.PI / 2);
  close(Math.expm1(1e-10), 1.00000000005e-10);
  close(Math.log1p(1e-10), 9.9999999995e-11);
  close(Math.sin(1e22), -0.8522008497671888);
  close(Math.cbrt(27), 3);
  equal([Math.hypot(3, 4), Math.sqrt(1e100), Math.trunc(-4.7), Math.round(-0.5), Math.round(2.5), Math.sign(-3)], [5, 1e50, -4, -0, 3, -1]);
  equal([Math.floor(-0.5), Math.ceil(-0.5), Math.fround(5.5), Math.fround(0.1), Math.clz32(1), Math.imul(0xffffffff, 5)], [-1, -0, 5.5, 0.10000000149011612, 31, -5]);
  equal([7 % -3, -7 % 3, 5.5 % 2, 2 ** 53 + 1, 0.1 + 0.2, 1 / 3], [1, -1, 1.5, 9007199254740992, 0.30000000000000004, 0.3333333333333333]);
  equal([(1 / 3).toFixed(5), (123.456).toPrecision(4), (255).toString(16), (0.000001234).toExponential(2), (1e21).toString(), (-1.5e-7).toString()], ["0.33333", "123.5", "ff", "1.23e-6", "1e+21", "-1.5e-7"]);
  equal([parseFloat("3.14e2xyz"), Number("0x10"), parseInt("-0101", 2), Number("  12.5  "), Number.MAX_SAFE_INTEGER, Number.EPSILON > 0], [314, 16, -5, 12.5, 9007199254740991, true]);
  equal([Math.max(), Math.min(1, "2", -3), Math.sumPrecise([1e20, 0.1, -1e20])], [null, -3, 0.1]);
  const samples = Array.from({ length: 1000 }, Math.random);
  equal(samples.every((sample) => sample >= 0 && sample < 1) && new Set(samples).size > 990, true);
});

test("strings", () => {
  const name = "Xbox";
  equal(`${name} ${300 + 60}`.padStart(12, "*").padEnd(14, "!"), "****Xbox 360!!");
  equal("a-b_c d".split(/[-_ ]/).map((part) => part.toUpperCase()).join("+"), "A+B+C+D");
  equal(["straße".toUpperCase(), "İ".toLowerCase().length, "ǅ".toLowerCase(), "ΑΣ".toLowerCase()], ["STRASSE", 2, "ǆ", "ας"]);
  equal(["🎮".length, [..."🎮a"].length, "🎮".codePointAt(0), String.fromCodePoint(0x1f3ae) === "🎮"], [2, 2, 0x1f3ae, true]);
  equal(["café".normalize("NFD").length, "café".normalize("NFC") === "café"], [5, true]);
  equal(["abc".at(-1), "abcabc".replaceAll("b", "[b]"), "  pad ".trim(), "ab".repeat(3), "abcdef".slice(-4, -1)], ["c", "a[b]ca[b]c", "pad", "ababab", "cde"]);
  equal([encodeURIComponent("a b&c/ü"), decodeURIComponent("%F0%9F%8E%AE"), escape("ü")], ["a%20b%26c%2F%C3%BC", "🎮", "%FC"]);
  equal(String.raw`a\n${1 + 1}`, "a\\n2");
  equal(["b", "a", "C", "ä"].sort(), ["C", "a", "b", "ä"]);
  equal(["a".localeCompare("b"), "x".isWellFormed(), "\ud800".toWellFormed() === "�"], [-1, true, true]);
  let long = "";
  for (let index = 0; index < 2000; index++) long += String.fromCharCode(97 + (index % 26));
  equal([long.length, long.lastIndexOf("xyz"), long.indexOf("zab")], [2000, 1973, 25]);
});

test("regex", () => {
  const date = /(?<year>\d{4})-(?<month>\d{2})-(?<day>\d{2})/u.exec("released 2005-11-22!");
  equal([date.index, date.groups.year, date.groups.month, date.groups.day], [9, "2005", "11", "22"]);
  equal("2005-11-22".replace(/(\d+)-(\d+)-(\d+)/, "$3/$2/$1"), "22/11/2005");
  equal([..."a1b22c333".matchAll(/[a-z](\d+)/g)].map((match) => match[1]), ["1", "22", "333"]);
  equal("price: $42, cost: $7".match(/(?<=\$)\d+/g), ["42", "7"]);
  equal("camelCaseString".replace(/[A-Z]/g, (letter) => `-${letter.toLowerCase()}`), "camel-case-string");
  equal(["Olá Привет 你好".match(/\p{L}+/gu), /^\p{Emoji}$/u.test("🎮"), /\bfoo\b/i.test("a FOO b")], [["Olá", "Привет", "你好"], true, true]);
  const sticky = /\d/y;
  sticky.lastIndex = 2;
  equal([sticky.test("ab3"), sticky.lastIndex, sticky.test("ab3")], [true, 3, false]);
  equal(["a,b;c".split(/[,;]/), /(a+)+b/.test("aaaaaaaaaaaaaaaaaaaaab"), /^(?:(\d+)|(\w+))$/.exec("abc")], [["a", "b", "c"], true, ["abc", null, "abc"]]);
  equal(RegExp.escape("a.b*c"), "\\x61\\.b\\*c");
});

test("generators, destructuring, proxies", () => {
  function* fibonacci() {
    let [previous, current] = [0, 1];
    for (;;) {
      yield previous;
      [previous, current] = [current, previous + current];
    }
  }
  equal(fibonacci().take(10).toArray(), [0, 1, 1, 2, 3, 5, 8, 13, 21, 34]);
  const { a, b: { c = 5, ...rest } = {}, ...others } = { a: 1, b: { d: 4, e: 5 }, f: 6 };
  equal([a, c, rest, others], [1, 5, { d: 4, e: 5 }, { f: 6 }]);
  const calls = [];
  const proxy = new Proxy({ value: 1 }, {
    get: (target, key, receiver) => (calls.push(`get ${String(key)}`), Reflect.get(target, key, receiver)),
    has: (target, key) => (calls.push(`has ${String(key)}`), key in target),
  });
  equal([proxy.value, "missing" in proxy, calls], [1, false, ["get value", "has missing"]]);
  const sorted = [{ n: 2, id: "a" }, { n: 1, id: "b" }, { n: 2, id: "c" }, { n: 1, id: "d" }].toSorted((left, right) => left.n - right.n);
  equal(sorted.map((entry) => entry.id).join(""), "bdac");
  equal([[1, [2, [3, [4]]]].flat(Infinity), [3, 1, 2].findLast((value) => value < 3), Object.entries({ x: 1 }).flatMap(([key, value]) => [key, value])], [[1, 2, 3, 4], 2, ["x", 1]]);
  const symbol = Symbol("tag");
  equal([typeof symbol, symbol.description, { [symbol]: 1 }[symbol], null ?? "fallback", undefined?.missing], ["symbol", "tag", 1, "fallback", undefined]);
  equal([typeof WeakRef, typeof FinalizationRegistry, typeof structuredClone, typeof globalThis], ["function", "function", "undefined", "object"]);
});

test("errors and stack traces", () => {
  function inner() {
    throw new RangeError("out of range");
  }
  function outer() {
    try {
      inner();
    } catch (error) {
      throw new Error("wrapped", { cause: error });
    } finally {
      outer.finallyRan = true;
    }
  }
  try {
    outer();
    throw new Error("did not throw");
  } catch (error) {
    equal([error.message, error.cause.name, error.cause instanceof RangeError, outer.finallyRan], ["wrapped", "RangeError", true, true]);
    equal([/at inner \(tests\.js:\d+:\d+\)/.test(error.cause.stack), /at outer \(tests\.js:\d+:\d+\)/.test(error.stack)], [true, true]);
  }
  function recurse(depth) {
    return recurse(depth + 1) + 1;
  }
  let overflow;
  try {
    recurse(0);
  } catch (error) {
    overflow = error;
  }
  equal([overflow instanceof RangeError || overflow instanceof Error, /stack/i.test(overflow.message)], [true, true]);
});

test("bigint", () => {
  equal((2n ** 100n).toString(), "1267650600228229401496703205376");
  let factorial = 1n;
  for (let index = 1n; index <= 30n; index++) factorial *= index;
  equal([factorial.toString(), (factorial / 10n ** 20n).toString(), (factorial % 1000000007n).toString()], ["265252859812191058636308480000000", "2652528598121", "109361473"]);
  equal([BigInt.asIntN(8, 255n).toString(), BigInt.asIntN(64, 2n ** 63n).toString(), (-7n / 2n).toString(), (-7n % 2n).toString()], ["-1", "-9223372036854775808", "-3", "-1"]);
  equal(
    [BigInt.asUintN(64, -1n), BigInt.asUintN(63, -1n), BigInt.asUintN(16, -1n), BigInt.asUintN(32, 2n ** 40n - 1n), BigInt.asUintN(64, -(2n ** 70n) - 5n), BigInt.asUintN(8, 257n), BigInt.asUintN(0, 9n)].map(String),
    ["18446744073709551615", "9223372036854775807", "65535", "4294967295", "18446744073709551611", "1", "0"],
  );
  equal([BigInt.asUintN.length, BigInt.asUintN.name], [2, "asUintN"]);
  equal([typeof 1n, 2n > 1, 1n == 1, 1n === 1, BigInt("0x1fffffffffffffffffffff").toString(), Number(2n ** 64n), BigInt(Number.MAX_SAFE_INTEGER) + 2n === 9007199254740993n], ["bigint", true, true, false, "38685626227668133590597631", 18446744073709552000, true]);
  equal([(123456789012345678901234567890n * 987654321098765432109876543210n).toString(), (1n << 200n >> 190n).toString(), (0xffn & 0x0fn | 0x100n ^ 1n).toString()], ["121932631137021795226185032733622923332237463801111263526900", "1024", "271"]);
});

test("promise and async ordering", async () => {
  const order = [];
  const record = (label) => () => order.push(label);
  setTimeout(record("timeout 0"), 0);
  setImmediate(record("immediate"));
  Promise.resolve().then(record("then 1")).then(record("then 2"));
  queueMicrotask(record("microtask"));
  (async () => {
    order.push("async start");
    await null;
    order.push("async after await");
    await new Promise((resolve) => setTimeout(resolve, 0));
    order.push("async after timeout");
  })();
  order.push("sync end");
  await sleep(20);
  equal(order, ["async start", "sync end", "then 1", "microtask", "async after await", "then 2", "timeout 0", "immediate", "async after timeout"]);

  const settled = await Promise.allSettled([Promise.resolve(1), Promise.reject(new Error("no")), sleep(1).then(() => 3)]);
  equal(settled.map((entry) => entry.status), ["fulfilled", "rejected", "fulfilled"]);
  equal(await Promise.race([sleep(15).then(() => "slow"), sleep(1).then(() => "fast")]), "fast");
  equal(await Promise.any([Promise.reject(new Error("a")), Promise.resolve("b")]), "b");
  const { promise, resolve } = Promise.withResolvers();
  setTimeout(resolve, 1, "resolved with argument");
  equal(await promise, "resolved with argument");
  async function* ticks() {
    for (let tick = 0; tick < 3; tick++) {
      await sleep(1);
      yield tick;
    }
  }
  const seen = [];
  for await (const tick of ticks()) seen.push(tick);
  equal(seen, [0, 1, 2]);
  let caught;
  try {
    await (async () => {
      throw new TypeError("async throw");
    })();
  } catch (error) {
    caught = error.message;
  }
  equal(caught, "async throw");
});

test("timers", async () => {
  const order = [];
  setTimeout(() => order.push(30), 30);
  setTimeout(() => order.push(10), 10);
  setTimeout(() => order.push(20), 20);
  setTimeout(() => order.push(0));
  setTimeout(() => order.push("0 again"), 0);
  const cancelled = setTimeout(() => order.push("cancelled"), 5);
  clearTimeout(cancelled);
  setTimeout((first, second) => order.push(first + second), 40, "argu", "ments");
  setTimeout(() => setTimeout(() => order.push("nested"), 1), 50);
  const started = performance.now();
  await sleep(120);
  const elapsed = performance.now() - started;
  equal(order, [0, "0 again", 10, 20, 30, "arguments", "nested"]);
  equal([elapsed >= 120, elapsed < 1000, typeof cancelled], [true, true, "number"]);

  const runs = [];
  await new Promise((resolve) => {
    const interval = setInterval(() => {
      runs.push(performance.now());
      if (runs.length < 3) return;
      clearInterval(interval);
      resolve();
    }, 20);
  });
  await sleep(60);
  equal([runs.length, runs[1] - runs[0] >= 20, runs[2] - runs[1] >= 20], [3, true, true]);
  const immediate = setImmediate(() => runs.push("cancelled immediate"));
  clearImmediate(immediate);
  await new Promise((resolve) => setImmediate(resolve));
  equal(runs.length, 3);
});

test("animation frames and message channel", async () => {
  const frames = [];
  await new Promise((resolve) => {
    requestAnimationFrame(function frame(timestamp) {
      frames.push(timestamp);
      if (frames.length < 3) return requestAnimationFrame(frame);
      resolve();
    });
  });
  const cancelledFrame = requestAnimationFrame(() => frames.push("cancelled"));
  cancelAnimationFrame(cancelledFrame);
  equal([frames.length, frames[2] > frames[1], frames[1] > frames[0], frames[2] <= performance.now()], [3, true, true, true]);

  const order = [];
  const channel = new MessageChannel();
  const received = new Promise((resolve) => {
    channel.port1.onmessage = (event) => {
      order.push(`message ${event.data.value}`);
      resolve();
    };
  });
  channel.port2.postMessage({ value: 42 });
  Promise.resolve().then(() => order.push("microtask"));
  order.push("sync");
  await received;
  equal(order, ["sync", "microtask", "message 42"]);
});

test("native functions", () => {
  equal([native.add(2, 40), native.add(0.5, 0.25), typeof native.onEvent], [42, 0.75, "function"]);
  native.onEvent((name, payload) => {
    globalThis.lastEvent = `${name}:${payload.x},${payload.y}`;
    return true;
  });
});

Promise.all(pending).then(() => {
  console.log(`TESTS ${passed} passed, ${failed} failed`);
  globalThis.testsFailed = failed;
});
