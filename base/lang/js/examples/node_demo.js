// base/lang/js/examples/node_demo.js
// Node.js example running on pure-shimu node.shimu.

const crypto = require("crypto");
const { join, basename } = require("path");
const os = require("os");
const leftPad = require("left-pad");
const isOdd = require("is-odd");
const isEven = require("is-even");
const is = require("is-thirteen");
const { fib, factorial } = require("./lib_math");

class PackageAudit {
  constructor(name, bytes) {
    this.name = name;
    this.bytes = bytes;
  }
  summary() {
    return `${this.name}: ${this.bytes} bytes on disk`;
  }
}

const audit = new PackageAudit("node_modules", 0);
const nums = [1, 2, 3, 4, 5, 6];
const evenSquares = nums.filter(x => isEven(x)).map(x => x * x);
const total = evenSquares.reduce((acc, n) => acc + n, 0);

const digest = crypto.createHash("sha256").update("shimu-js-demo").digest("hex");
const encoded = Buffer.from("shimu buffer roundtrip").toString("base64");
const decoded = Buffer.from(encoded, "base64").toString("utf8");

console.log(`runtime      : ${process.version} (v8=${process.versions.v8}, os=${os.platform()})`);
console.log(`audit        : ${audit.summary()}`);
console.log(`left-pad     : "${leftPad("42", 6, "0")}"`);
console.log(`is-odd(7)    : ${isOdd(7)} | is-even(8): ${isEven(8)}`);
console.log(`is-thirteen  : 13=${is(13).thirteen()} XIII=${is("XIII").thirteen()} 12~=${is(12).roughly.thirteen()}`);
console.log(`local require: fib(10)=${fib(10)} 6!=${factorial(6)}`);
console.log(`pipeline     : evenSquares=[${evenSquares.join(",")}] sum=${total}`);
console.log(`path         : ${join("lang", "js", basename("x/node_demo.js"))}`);
console.log(`sha256       : ${digest.slice(0, 24)}...`);
console.log(`buffer       : ${encoded} -> "${decoded}"`);

setTimeout(() => {
  console.log("event loop   : setTimeout callback drained");
}, 0);
