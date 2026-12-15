// base/lang/js/examples/coercion_museum.js
// ECMA-262 Abstract Equality & ToPrimitive coercion parity check.

console.log("=== JavaScript Type Coercion ===");
console.log("typeof null         =>", typeof null);
console.log("typeof NaN          =>", typeof NaN);
console.log("NaN === NaN         =>", NaN === NaN);
console.log("null == undefined   =>", null == undefined);
console.log("null === undefined  =>", null === undefined);
console.log('"5" + 1             =>', "5" + 1);
console.log('"5" - 1             =>', "5" - 1);
console.log("true + true         =>", true + true);
console.log("[] + []             =>", JSON.stringify([] + []));
console.log("[] + {}             =>", [] + {});
console.log('"" == 0             =>', "" == 0);
console.log('"0" == false        =>', "0" == false);
console.log("[] == ![]           =>", [] == ![]);
console.log("[10, 2, 1].sort()   =>", [10, 2, 1].sort().join(","));
