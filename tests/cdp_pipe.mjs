// Chromium tarayıcısını borudan denetler: stdin'e satır satır JSON alır, yanıtları stdout'a satır satır yazar.
// Eklenti yükleme yalnızca boru üzerinden açık ve Python, Windows'ta 3 ve 4 numaralı boruları aktaramıyor.
import { spawn } from "node:child_process";
import { createInterface } from "node:readline";

const [exe, ...args] = process.argv.slice(2);
const browser = spawn(exe, args, { stdio: ["ignore", "ignore", "ignore", "pipe", "pipe"] });
browser.on("exit", () => process.exit(0));
createInterface({ input: process.stdin }).on("line", (line) => browser.stdio[3].write(line + "\0")).on("close", () => browser.kill());
let rest = "";
browser.stdio[4].setEncoding("utf8").on("data", (text) => {
  const parts = (rest + text).split("\0");
  rest = parts.pop();
  for (const part of parts) process.stdout.write(part + "\n");
});
