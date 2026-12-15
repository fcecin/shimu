// base/lang/js/examples/lib_math.js — Local CommonJS helper module
function fib(n) {
  if (n <= 1) return n;
  var a = 0, b = 1;
  for (var i = 2; i <= n; i++) {
    var t = a + b;
    a = b;
    b = t;
  }
  return b;
}

function factorial(n) {
  var out = 1;
  for (var i = 2; i <= n; i++) out *= i;
  return out;
}

module.exports = { fib: fib, factorial: factorial };
