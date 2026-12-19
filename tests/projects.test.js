import assert from "node:assert/strict";
import { createHash, randomUUID } from "node:crypto";
import { mkdtemp, mkdir, readFile, rm, writeFile } from "node:fs/promises";
import http from "node:http";
import { tmpdir } from "node:os";
import { join } from "node:path";
import test from "node:test";
import { planBuilds, shardTargets } from "../scripts/plan.mjs";
import {
  parseAppImageHeader,
  publishReleaseDir,
  registerMissingProjects,
  syncProjectMetadata,
  validateReleaseBuild,
} from "../scripts/publish.mjs";
import { boardTailSize, detectImageContentType, loadPartitionsConfig, repoRoot, supportedBoards, validateRepo } from "../scripts/validate.mjs";

const sha256 = (bytes) => createHash("sha256").update(bytes).digest("hex");

function makeFakeAppBin({
  chipId = 9,
  version = "1.0.0",
  projectName = "blink",
  idfVersion = "v5.5.4",
  elfShaHex = "ab".repeat(32),
  extraBytes = 64,
} = {}) {
  const buf = Buffer.alloc(288 + extraBytes, 0);
  buf[0] = 0xe9;
  buf.writeUInt16LE(chipId, 12);
  buf.writeUInt32LE(0xabcd5432, 32);
  buf.write(version, 48, 32, "ascii");
  buf.write(projectName, 80, 32, "ascii");
  buf.write(idfVersion, 144, 32, "ascii");
  Buffer.from(elfShaHex, "hex").copy(buf, 176);
  buf.fill(0x42, 288);
  return buf;
}

function makeFakeWebp(payload = "demo") {
  const body = Buffer.from(payload, "utf8");
  const buf = Buffer.alloc(12 + body.length);
  buf.write("RIFF", 0, "ascii");
  buf.writeUInt32LE(4 + body.length, 4);
  buf.write("WEBP", 8, "ascii");
  body.copy(buf, 12);
  return buf;
}

test("repository passes full manifest and entrypoint validation", async () => {
  const { sdk, projects } = await validateRepo();
  assert.match(sdk.tag, /^v\d+\.\d+\.\d+/);
  const expectedSlugs = [
    "fingertype-xiao",
    "xiao-blink",
    "xiao-lorahub",
    "xiao-sense-esp-claw",
    "zclaw",
  ];
  assert.deepEqual(
    projects.map((p) => p.slug),
    expectedSlugs,
  );
  for (const p of projects) {
    assert.ok(p.boards.length >= 1);
    for (const b of p.boards) {
      assert.ok(supportedBoards.has(b), `unexpected board ${b}`);
    }
    assert.equal(p.repo_path, `projects/${p.slug}`);
  }
});

test("custom tail layouts must fit the smallest supported flash", async () => {
  const dir = await mkdtemp(join(tmpdir(), "esphub-tail-"));
  const layout = {
    app_slot_size: 0x3c0000,
    partitions: [
      { label: "system", subtype: "fat", size: 0x200000, image: true },
      { label: "storage", subtype: "fat", size: 0x20000 },
    ],
  };
  const board = "seeed-studio/xiao-esp32-s3-sense";
  try {
    const saveLayout = () => writeFile(join(dir, "partitions.json"), JSON.stringify(layout));
    await saveLayout();
    assert.equal(boardTailSize(board), 0x5e0000);
    assert.equal(boardTailSize("seeed-studio/xiao-esp32-c5"), 0x5e0000);
    assert.equal(boardTailSize("seeed-studio/xiao-esp32-c3"), 0x1e0000);
    const effective = await loadPartitionsConfig("example", dir, boardTailSize(board));
    assert.equal(effective.partitions[0].subtype, 0x81);
    assert.equal(effective.partitions[0].image, true);

    layout.partitions[1].size += 4096;
    await saveLayout();
    await assert.rejects(loadPartitionsConfig("example", dir, boardTailSize(board)), /exceeds board mutable tail/);
    await loadPartitionsConfig("example", dir, boardTailSize("seeed-studio/xiao-esp32-s3-plus"));

    layout.partitions[1].label = "launcher_a";
    await saveLayout();
    await assert.rejects(loadPartitionsConfig("example", dir, boardTailSize(board)), /reserved partition label/);
  } finally {
    await rm(dir, { recursive: true, force: true });
  }
});

test("XIAO ESP32-C3/C5/C6 are registered with a full-tail 4 MB partition table", async () => {
  for (const board of ["seeed-studio/xiao-esp32-c3", "seeed-studio/xiao-esp32-c5", "seeed-studio/xiao-esp32-c6"]) {
    assert.ok(supportedBoards.has(board), `missing ${board}`);
  }
  const rows = (await readFile(join(repoRoot, "common", "partitions", "4mb.csv"), "utf8"))
    .split(/\r?\n/)
    .filter((line) => line.trim() && !line.trimStart().startsWith("#"))
    .map((line) => line.split(",").map((cell) => cell.trim()));
  const app = rows.at(-1);
  assert.deepEqual(app.slice(0, 3), ["app", "app", "ota_2"]);
  assert.equal(Number(app[3]) + Number(app[4]), 4 * 1024 * 1024);
});

test("validateRepo accepts an empty or missing projects/ directory", async () => {
  const work = await mkdtemp(join(tmpdir(), "esphub-empty-"));
  try {
    await writeFile(join(work, "sdk.version"), "v9.1.0\n");
    const missing = await validateRepo({ root: work });
    assert.deepEqual(missing.projects, []);
    await mkdir(join(work, "projects"));
    await writeFile(join(work, "projects", ".gitkeep"), "");
    const empty = await validateRepo({ root: work });
    assert.equal(empty.sdk.tag, "v9.1.0");
    assert.deepEqual(empty.projects, []);
  } finally {
    await rm(work, { recursive: true, force: true });
  }
});

test("planBuilds yields an empty matrix when there are no projects", () => {
  const sha = "a".repeat(40);
  for (const args of [
    { changedFiles: null, eventName: "push", refName: "main" },
    { changedFiles: [".github/workflows/projects.yml"], eventName: "pull_request" },
    { changedFiles: ["projects/blink/main.cpp"], eventName: "pull_request" },
    { eventName: "workflow_dispatch" },
    { changedFiles: ["README.md"], eventName: "push", refType: "tag", refName: "v1.2.3" },
  ]) {
    const plan = planBuilds({ allProjects: [], sha, ...args });
    assert.deepEqual(plan.buildProjects, []);
    assert.deepEqual(plan.buildTargets, []);
    assert.deepEqual(plan.metadataProjects, []);
    assert.deepEqual(plan.shards, []);
  }
  assert.throws(
    () => planBuilds({ allProjects: [], eventName: "workflow_dispatch", manualProject: "blink", sha }),
    /Unknown project slug/,
  );
});

test("detectImageContentType checks magic headers and extensions", () => {
  assert.equal(detectImageContentType(makeFakeWebp(), "cover.webp"), "image/webp");
  assert.equal(detectImageContentType(makeFakeWebp(), "cover.png"), null);
  const png = Buffer.from([0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a, 0, 0, 0, 0]);
  assert.equal(detectImageContentType(png, "shot.png"), "image/png");
  const jpg = Buffer.from([0xff, 0xd8, 0xff, 0xe0, 0, 16, 0x4a, 0x46, 0x49, 0x46, 0, 1]);
  assert.equal(detectImageContentType(jpg, "shot.jpg"), "image/jpeg");
});

test("planBuilds handles initial push, code edits, metadata-only edits, shared inputs, board filter, and tags", async () => {
  const all = [
    { slug: "blink", boards: ["seeed-studio/xiao-esp32-s3", "seeed-studio/xiao-esp32-s3-plus", "seeed-studio/xiao-esp32-s3-sense", "seeed-studio/xiao-esp32-s3-wio-sx1262-kit"] },
  ];
  const sha = "a".repeat(40);
  const sample = all.find((p) => p.slug === "blink");
  assert.ok(sample);

  const initial = planBuilds({ allProjects: all, changedFiles: null, sha });
  assert.equal(initial.version, "a".repeat(12));
  assert.equal(initial.buildProjects.length, all.length);
  assert.equal(initial.buildTargets.length, 4);
  assert.equal(initial.publish, true);

  const singleEdit = planBuilds({
    allProjects: all,
    changedFiles: [`projects/${sample.slug}/main.c`],
    eventName: "pull_request",
    sha,
  });
  assert.deepEqual(singleEdit.buildProjects, [sample.slug]);
  assert.deepEqual(singleEdit.metadataProjects, [sample.slug]);
  assert.equal(singleEdit.buildTargets.length, sample.boards.length);
  assert.equal(singleEdit.publish, false);

  const metaOnly = planBuilds({
    allProjects: all,
    changedFiles: [`projects/${sample.slug}/project.json`],
    eventName: "push",
    refName: "main",
    sha,
  });
  assert.deepEqual(metaOnly.buildProjects, []);
  assert.deepEqual(metaOnly.buildTargets, []);
  assert.deepEqual(metaOnly.metadataProjects, [sample.slug]);
  assert.deepEqual(metaOnly.shards, []);
  assert.equal(metaOnly.publish, true);

  const sharedEdit = planBuilds({
    allProjects: all,
    changedFiles: ["common/app/sdkconfig.defaults"],
    eventName: "pull_request",
    sha,
  });
  assert.equal(sharedEdit.buildTargets.length, 4);

  const boardFiltered = planBuilds({
    allProjects: all,
    eventName: "workflow_dispatch",
    manualBoard: "seeed-studio/xiao-esp32-s3",
    sha,
  });
  assert.equal(boardFiltered.buildTargets.length, 1);
  for (const t of boardFiltered.buildTargets) {
    assert.ok(t.endsWith(`:${"seeed-studio/xiao-esp32-s3"}`));
  }

  const tagged = planBuilds({
    allProjects: all,
    changedFiles: ["README.md"],
    eventName: "push",
    refType: "tag",
    refName: "v1.2.3",
    sha,
  });
  assert.equal(tagged.version, "1.2.3");
  assert.equal(tagged.buildTargets.length, 4);
  assert.equal(tagged.publish, true);
});

test("shardTargets isolates factory-demo and groups by board", () => {
  assert.deepEqual(
    shardTargets(["b:vendor/board-2", "factory-demo:vendor/board-1", "a:vendor/board-1"]),
    [
      { shard: 1, targets: ["factory-demo:vendor/board-1"] },
      { shard: 2, targets: ["a:vendor/board-1", "b:vendor/board-2"] },
    ],
  );
  const many = shardTargets([
    "a:v/b1", "b:v/b1", "c:v/b1", "d:v/b2", "e:v/b2", "f:v/b2", "g:v/b2",
  ]);
  assert.equal(many.length, 2);
  assert.equal(many[0].targets.length + many[1].targets.length, 7);
});

test("parseAppImageHeader and validateReleaseBuild verify binary integrity", () => {
  const elfSha = "cd".repeat(32);
  const appBytes = makeFakeAppBin({ chipId: 9, elfShaHex: elfSha, idfVersion: "v5.5.4" });
  const header = parseAppImageHeader(appBytes);
  assert.equal(header.chipId, 9);
  assert.equal(header.idfVersion, "5.5.4");
  assert.equal(header.elfSha256, elfSha);

  const descriptor = {
    project_id: randomUUID(),
    board_id: "seeed-studio/xiao-esp32-s3",
    soc: "esp32s3",
    version: "abcdef123456",
    sdk_version: "8.2.0",
    idf_version: "5.5.4",
    source_revision: "e".repeat(40),
    app: {
      file: "app.bin",
      size: appBytes.length,
      sha256: sha256(appBytes),
      elf_sha256: elfSha,
    },
  };
  const validated = validateReleaseBuild(descriptor, appBytes);
  assert.equal(validated.app.elf_sha256, elfSha);

  const wrongChip = makeFakeAppBin({ chipId: 13 });
  assert.throws(
    () =>
      validateReleaseBuild(
        { ...descriptor, app: { file: "app.bin", size: wrongChip.length, sha256: sha256(wrongChip) } },
        wrongChip,
      ),
    /chip_id/,
  );
});

test("syncProjectMetadata and publishReleaseDir exercise EspHub /v1 publish flow", async () => {
  const work = await mkdtemp(join(tmpdir(), "esphub-test-"));
  const projectId = randomUUID();
  const staged = new Map();
  const existingImageBytes = makeFakeWebp("existing-cover");
  const existingImageSha = sha256(existingImageBytes);
  const newImageBytes = makeFakeWebp("new-screenshot");
  const newImageSha = sha256(newImageBytes);

  const server = http.createServer(async (req, res) => {
    const chunks = [];
    for await (const chunk of req) chunks.push(chunk);
    const bodyBuf = Buffer.concat(chunks);
    const url = new URL(req.url, "http://127.0.0.1");

    if (req.method === "PUT" && url.pathname.startsWith("/r2/")) {
      const id = url.pathname.slice("/r2/".length);
      staged.set(id, {
        bytes: bodyBuf,
        contentType: req.headers["content-type"],
      });
      res.statusCode = 200;
      res.end();
      return;
    }

    assert.equal(req.headers.authorization, "Bearer ak_test_personal_key");
    res.setHeader("Content-Type", "application/json");

    if (req.method === "POST" && url.pathname === "/v1/uploads") {
      const parsed = JSON.parse(bodyBuf.toString("utf8"));
      const uploads = parsed.files.map((f) => {
        const id = randomUUID();
        return {
          id,
          method: "PUT",
          url: `http://127.0.0.1:${server.address().port}/r2/${id}`,
          headers: { "Content-Type": f.content_type, "Content-Length": String(f.size) },
          expires_at: new Date(Date.now() + 900_000).toISOString(),
        };
      });
      res.statusCode = 201;
      res.end(JSON.stringify({ uploads }));
      return;
    }

    if (req.method === "GET" && url.pathname === `/v1/projects/${projectId}`) {
      res.end(
        JSON.stringify({
          id: projectId,
          images: [{ sha256: existingImageSha, content_type: "image/webp", size: existingImageBytes.length }],
        }),
      );
      return;
    }

    if (req.method === "PUT" && url.pathname === `/v1/projects/${projectId}`) {
      const parsed = JSON.parse(bodyBuf.toString("utf8"));
      assert.equal(parsed.images.length, 2);
      assert.equal(parsed.images[0].sha256, existingImageSha);
      assert.equal(parsed.images[0].upload_id, undefined);
      assert.equal(parsed.images[1].sha256, newImageSha);
      assert.ok(staged.has(parsed.images[1].upload_id));
      res.end(JSON.stringify({ id: projectId, name: parsed.name }));
      return;
    }

    if (req.method === "POST" && url.pathname === `/v1/projects/${projectId}/releases`) {
      const parsed = JSON.parse(bodyBuf.toString("utf8"));
      const uploaded = staged.get(parsed.app.upload_id);
      assert.ok(uploaded);
      assert.equal(sha256(uploaded.bytes), parsed.app.sha256);
      for (const part of parsed.partitions || []) {
        if (part.upload_id) {
          const image = staged.get(part.upload_id);
          assert.equal(image.contentType, "application/octet-stream");
          assert.equal(image.bytes.length, part.image_size);
          assert.equal(sha256(image.bytes), part.sha256);
        }
      }
      res.statusCode = 201;
      res.end(
        JSON.stringify({
          project_id: projectId,
          board_id: parsed.board_id,
          version: parsed.version,
          promoted: parsed.promote,
          app_slot_size: parsed.app_slot_size,
          partitions: parsed.partitions,
        }),
      );
      return;
    }

    if (req.method === "POST" && url.pathname === "/v1/projects") {
      res.statusCode = 201;
      res.end(JSON.stringify({ id: randomUUID() }));
      return;
    }

    res.statusCode = 404;
    res.end(JSON.stringify({ error: "not found" }));
  });

  await new Promise((r) => server.listen(0, "127.0.0.1", r));
  const apiUrl = `http://127.0.0.1:${server.address().port}`;

  try {
    const imgExistingPath = join(work, "cover.webp");
    const imgNewPath = join(work, "shot.webp");
    await writeFile(imgExistingPath, existingImageBytes);
    await writeFile(imgNewPath, newImageBytes);

    const synced = await syncProjectMetadata({
      project: {
        slug: "blink",
        id: projectId,
        name: "Test Project",
        description: "Test description",
        repo_path: "projects/blink",
        images: [
          {
            file: "cover.webp",
            path: imgExistingPath,
            is_cover: true,
            content_type: "image/webp",
            size: existingImageBytes.length,
            sha256: existingImageSha,
          },
          {
            file: "shot.webp",
            path: imgNewPath,
            is_cover: false,
            content_type: "image/webp",
            size: newImageBytes.length,
            sha256: newImageSha,
          },
        ],
      },
      apiUrl,
      apiKey: "ak_test_personal_key",
    });
    assert.equal(synced.id, projectId);

    const appBytes = makeFakeAppBin({ chipId: 9, elfShaHex: "12".repeat(32) });
    const distDir = join(work, "dist");
    await mkdir(distDir, { recursive: true });
    await writeFile(join(distDir, "app.bin"), appBytes);
    await writeFile(
      join(distDir, "build.json"),
      JSON.stringify({
        project_slug: "blink",
        project_id: projectId,
        board_id: "seeed-studio/xiao-esp32-s3",
        soc: "esp32s3",
        version: "0.1.0",
        sdk_version: "8.2.0",
        idf_version: "5.5.4",
        source_revision: "f".repeat(40),
        app: {
          file: "app.bin",
          size: appBytes.length,
          sha256: sha256(appBytes),
          elf_sha256: "12".repeat(32),
        },
      }),
    );

    const release = await publishReleaseDir({
      dir: distDir,
      apiUrl,
      apiKey: "ak_test_personal_key",
      promote: true,
    });
    assert.equal(release.status, 201);
    assert.equal(release.body.version, "0.1.0");
    assert.equal(release.body.promoted, true);

    const partImage = Buffer.alloc(4096, 0xA5);
    await mkdir(join(distDir, "partitions"));
    await writeFile(join(distDir, "partitions", "system.bin"), partImage);
    const custom = JSON.parse(await readFile(join(distDir, "build.json"), "utf8"));
    Object.assign(custom, {
      version: "0.2.0",
      app_slot_size: 0x3c0000,
      partitions: [
        { label: "system", type: 1, subtype: 0x81, size: 0x200000,
          file: "partitions/system.bin", sha256: sha256(partImage), image_size: partImage.length },
        { label: "storage", type: 1, subtype: 0x81, size: 0x20000 },
      ],
    });
    await writeFile(join(distDir, "build.json"), JSON.stringify(custom));
    const customRelease = await publishReleaseDir({ dir: distDir, apiUrl, apiKey: "ak_test_personal_key" });
    assert.equal(customRelease.body.app_slot_size, 0x3c0000);
    assert.ok(customRelease.body.partitions[0].upload_id);
    assert.equal(customRelease.body.partitions[1].upload_id, undefined);

    custom.partitions[1].size += 4096;
    assert.throws(
      () => validateReleaseBuild(custom, appBytes, new Map([["system", partImage]])),
      /exceeds board mutable tail/,
    );

    const tmpRepo = join(work, "repo");
    await mkdir(join(tmpRepo, "projects", "demo"), { recursive: true });
    await writeFile(join(tmpRepo, "sdk.version"), "v8.2.0\n");
    await writeFile(join(tmpRepo, "projects", "demo", "main.cpp"), "void app_main() {}\n");
    await writeFile(
      join(tmpRepo, "projects", "demo", "project.json"),
      JSON.stringify({ name: "Demo", description: "Test", boards: ["seeed-studio/xiao-esp32-s3"] }),
    );
    const created = await registerMissingProjects({
      root: tmpRepo,
      apiUrl,
      apiKey: "ak_test_personal_key",
    });
    assert.equal(created.length, 1);
    assert.equal(created[0].slug, "demo");
  } finally {
    server.close();
    await rm(work, { recursive: true, force: true });
  }
});
