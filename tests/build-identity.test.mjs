import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import { createHash } from 'node:crypto';
import { copyFile, mkdir, mkdtemp, readFile, rm, stat, writeFile } from 'node:fs/promises';
import { tmpdir } from 'node:os';
import path from 'node:path';
import test from 'node:test';
import { fileURLToPath } from 'node:url';

const root = fileURLToPath(new URL('../', import.meta.url));

test('build identity survives source edits until rebuilt and refreshes on incremental builds', async () => {
  const directory = await mkdtemp(path.join(tmpdir(), 'world-build-identity-'));
  const output = path.join(directory, 'build');
  const buildEnvironment = { ...process.env };
  const run = (command, args) => {
    const result = spawnSync(command, args, {
      encoding: 'utf8',
      timeout: 30000,
      env: buildEnvironment,
    });
    assert.equal(result.status, 0, `${result.error ?? ''}\n${result.stdout}\n${result.stderr}`);
    return result.stdout;
  };
  const build = () => run('cmake', ['--build', output, '--target', 'build_identity_fixture']);
  const identity = () => {
    const [buildTime, ...lines] = run(path.join(output, 'build_identity_fixture'), [])
      .trim()
      .split('\n');
    return {
      buildTime,
      sources: Object.fromEntries(lines.map((line) => line.split('\t'))),
    };
  };
  try {
    await mkdir(path.join(directory, 'cmake'), { recursive: true });
    await mkdir(path.join(directory, 'server/catalog'), { recursive: true });
    for (const file of [
      'cmake/BuildIdentity.cmake',
      'cmake/GenerateBuildIdentity.cmake',
      'cmake/build_info.cpp.in',
      'server/catalog/build_info.hpp',
    ]) {
      await copyFile(path.join(root, file), path.join(directory, file));
    }
    await writeFile(
      path.join(directory, 'CMakeLists.txt'),
      `cmake_minimum_required(VERSION 3.20)
project(build_identity_fixture LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
include(cmake/BuildIdentity.cmake)
add_executable(build_identity_fixture server/main.cpp "\${WORLD_BUILD_INFO_SOURCE}")
add_dependencies(build_identity_fixture world_build_identity)
target_include_directories(build_identity_fixture PRIVATE server)
`,
    );
    await writeFile(
      path.join(directory, 'server/main.cpp'),
      `#include "catalog/build_info.hpp"
#include "fixture.hpp"
#include <iostream>
int main() {
  const auto& build = florr::catalog::build_info();
  std::cout << build.build_time << '\\n';
  for (const auto& source : build.source_sha256) {
    std::cout << source.path << '\\t' << source.sha256 << '\\n';
  }
}
`,
    );
    const header = path.join(directory, 'server/fixture.hpp');
    await writeFile(header, '#pragma once\n');
    run('cmake', ['-S', directory, '-B', output, '-DCMAKE_BUILD_TYPE=Release']);
    build();
    const original = identity();
    assert.match(original.buildTime, /^\d{4}-\d{2}-\d{2}T\d{2}:\d{2}:\d{2}Z$/);
    assert.equal(
      original.sources['server/fixture.hpp'],
      createHash('sha256')
        .update(await readFile(header))
        .digest('hex'),
    );
    const generated = path.join(output, 'generated/Release/build_info.cpp');
    const originalStat = await stat(generated);
    build();
    assert.deepEqual(identity(), original, 'no-op builds preserve the embedded identity');
    assert.equal((await stat(generated)).mtimeMs, originalStat.mtimeMs);

    await writeFile(header, '#pragma once\ninline constexpr int fixture_version = 2;\n');
    assert.deepEqual(identity(), original, 'running binaries retain their actual build inputs');
    build();
    const rebuilt = identity();
    assert.notEqual(rebuilt.sources['server/fixture.hpp'], original.sources['server/fixture.hpp']);
    assert.equal(
      rebuilt.sources['server/fixture.hpp'],
      createHash('sha256')
        .update(await readFile(header))
        .digest('hex'),
    );

    const added = path.join(directory, 'server/added.hpp');
    await writeFile(added, '#pragma once\n');
    build();
    assert.equal(
      identity().sources['server/added.hpp'],
      createHash('sha256')
        .update(await readFile(added))
        .digest('hex'),
      'new headers are detected without an explicit configure step',
    );
    await rm(added);
    build();
    assert.equal(Object.hasOwn(identity().sources, 'server/added.hpp'), false);

    buildEnvironment.SOURCE_DATE_EPOCH = '946684800';
    build();
    assert.equal(identity().buildTime, '2000-01-01T00:00:00Z');
    buildEnvironment.SOURCE_DATE_EPOCH = '946684801';
    build();
    assert.equal(identity().buildTime, '2000-01-01T00:00:01Z');
  } finally {
    await rm(directory, { recursive: true, force: true });
  }
});
