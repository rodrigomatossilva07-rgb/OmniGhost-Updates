#!/usr/bin/env node
import fs from "fs";
import path from "path";

const files = [
  "C:\\Users\\Rodrigo Silva\\Downloads\\OmniGhost\\src\\project\\config\\strings\\strings.manifest.json",
  "C:\\Users\\Rodrigo Silva\\Downloads\\OmniGhost\\src\\project\\config\\strings\\protection.config.json",
];

for (const file of files) {
  try {
    const buf = fs.readFileSync(file);
    const content = buf.toString("utf8");
    let issues = 0;
    for (let i = 0; i < content.length; i++) {
      const code = content.charCodeAt(i);
      if (code >= 0x80 && code <= 0x9F) {
        console.log(file + ":" + (content.slice(0, i).split("\n").length) + ": controle U+" + code.toString(16).toUpperCase());
        issues++;
      }
    }
    if (issues === 0) {
      console.log(file + ": LIMPO");
    }
  } catch (e) {
    console.log(file + ": ERRO " + e.message);
  }
}
