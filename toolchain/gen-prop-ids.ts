import { writeFileSync } from "node:fs";
import { resolve } from "node:path";
import { EVENT_NAMES, PROP_NAMES, VIEW_TYPES } from "../packages/react-native/src/prop-names";
import { TV_BUTTONS } from "../packages/react-native/src/tv";

function constantName(prefix: string, name: string) {
  return `${prefix}_${name.replace(/([a-z0-9])([A-Z])/g, "$1_$2").replace(/([A-Z]+)([A-Z][a-z])/g, "$1_$2").toUpperCase()}`;
}

function enumBlock(typeName: string, prefix: string, names: readonly string[]) {
  const lines = names.map((name, index) => `  ${constantName(prefix, name)} = ${index},`);
  return [`typedef enum {`, ...lines, `  ${prefix}_COUNT = ${names.length},`, `} ${typeName};`].join("\n");
}

export function generatePropIdsHeader() {
  return [
    "#pragma once",
    "",
    enumBlock("PropId", "PROP", PROP_NAMES),
    "",
    enumBlock("ViewType", "VIEW", VIEW_TYPES),
    "",
    enumBlock("EventId", "EVENT", EVENT_NAMES),
    "",
    enumBlock("InputButton", "BUTTON", TV_BUTTONS),
    "",
  ].join("\n");
}

if (import.meta.main) {
  const path = resolve(import.meta.dir, "../native/ui/prop-ids.h");
  writeFileSync(path, generatePropIdsHeader());
  console.log(path);
}
