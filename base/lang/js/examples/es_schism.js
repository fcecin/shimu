// base/lang/js/examples/es_schism.js
// Run the same ES3-compatible probe under es3.shimu, es5.shimu, and es6.shimu
// to compare feature availability across ECMAScript editions.

function probe(label, fn) {
  try {
    console.log(label + " => " + fn());
  } catch (e) {
    console.log(label + " => THREW " + e);
  }
}

console.log("=== ECMAScript Era Probe (" + process.versions.compat + ") ===");

probe("JSON.stringify", function() {
  return JSON.stringify({ era: process.versions.compat, ok: true });
});

probe("Array.prototype.map", function() {
  return [1, 2, 3].map(function(x) { return x * 10; }).join(",");
});

probe("Object.keys", function() {
  return Object.keys({ a: 1, b: 2 }).join(",");
});

probe("String.prototype.trim", function() {
  return "[" + "  hello  ".trim() + "]";
});

probe("String.prototype.startsWith", function() {
  return "shimu".startsWith("doc");
});

probe("Array.prototype.includes", function() {
  return [10, 20, 30].includes(20);
});
