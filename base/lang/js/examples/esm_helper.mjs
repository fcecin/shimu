// base/lang/js/examples/esm_helper.mjs — ES Module helper
export const ERA = "ECMAScript Modules (ESM)";

export function greet(who) {
  return `Hello ${who} from ${ERA}!`;
}

export default function double(n) {
  return n * 2;
}
