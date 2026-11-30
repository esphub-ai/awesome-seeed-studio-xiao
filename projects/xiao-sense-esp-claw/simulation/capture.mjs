import assert from "node:assert/strict";
import { once } from "node:events";
import { readFile } from "node:fs/promises";
import { createServer } from "node:http";
import { join } from "node:path";
import { chromium } from "playwright-core";

const [assetPath, outputDir, executablePath] = process.argv.slice(2);
const asset = await readFile(assetPath);
const server = createServer((_req, res) => {
  res.writeHead(200, { "Content-Type": "text/html; charset=utf-8", "Content-Encoding": "gzip" });
  res.end(asset);
});
server.listen(0, "127.0.0.1");
await once(server, "listening");

try {
  const browser = await chromium.launch({ executablePath, args: ["--no-sandbox"] });
  try {
    const page = await browser.newPage({ viewport: { width: 1280, height: 920 }, locale: "en-US", timezoneId: "UTC" });
    const unexpected = [];
    const errors = [];
    const posts = [];
    const config = {};
    page.on("pageerror", (error) => errors.push(error.message));
    await page.route("**/api/**", async (route) => {
      const request = route.request();
      const { pathname } = new URL(request.url());
      let body;
      switch (pathname) {
        case "/api/status":
          body = { boot_id: "host-simulation", wifi_connected: false, ip: "", ap_active: true,
            ap_ssid: "ESP-Claw", ap_ip: "192.168.4.1", wifi_mode: "AP", storage_base_path: "/fatfs" };
          break;
        case "/api/config":
          if (request.method() === "POST") {
            const patch = request.postDataJSON();
            posts.push(patch);
            Object.assign(config, patch);
            body = { ok: true, applied: Object.keys(patch).length };
          } else {
            body = config;
          }
          break;
        case "/api/capabilities":
          body = { capabilities: [] };
          break;
        case "/api/lua-modules":
          body = { modules: [] };
          break;
        default:
          unexpected.push(pathname);
          await route.fulfill({ status: 404 });
          return;
      }
      await route.fulfill({ json: body });
    });

    await page.goto(`http://127.0.0.1:${server.address().port}/#start`);
    await page.getByRole("heading", { name: "Finish Initial Device Setup" }).waitFor();
    const token = page.locator('input[type="password"]');
    await token.waitFor();
    await page.screenshot({ path: join(outputDir, "cover.png"), fullPage: true });
    console.log("Rendered embedded setup wizard from the pinned firmware HTML bundle.");

    await token.fill("simulation-placeholder");
    await page.getByLabel(/^Model/).fill("simulation-model");
    await page.getByRole("button", { name: "Save and Continue" }).click();
    await page.getByText("No IM platform added yet").waitFor();
    assert.ok(posts.some((patch) => patch.llm_api_key === "simulation-placeholder"));
    await page.screenshot({ path: join(outputDir, "setup-messaging.png"), fullPage: true });
    console.log("Saved the LLM configuration to the simulated API and advanced to messaging setup.");
    assert.deepEqual(errors, []);
    assert.deepEqual(unexpected, []);
  } finally {
    await browser.close();
  }
} finally {
  server.close();
}
