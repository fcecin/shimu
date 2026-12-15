// base/lang/js/examples/esm_demo.mjs — ES Module (.mjs auto-detected!)
import double, { ERA, greet } from "./esm_helper.mjs";
import path from "node:path";
import leftPad from "left-pad";

console.log(greet("shimu"));
console.log("default export double(21) =", double(21));
console.log("node:path join            =", path.join("esm", "demo", "module.mjs"));
console.log("esm left-pad              =", leftPad("ESM", 7, "."));

try {
  require("fs");
} catch (e) {
  console.log("CJS/ESM mode check        =", e.name + ": " + e.message);
}
