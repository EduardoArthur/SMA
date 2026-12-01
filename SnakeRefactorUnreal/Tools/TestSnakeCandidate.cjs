'use strict';

const { spawn } = require('node:child_process');
const { createHash } = require('node:crypto');
const { createReadStream } = require('node:fs');
const fs = require('node:fs/promises');
const path = require('node:path');

const project = 'SnakeRefactorUnreal';
const timeoutMs = 180_000;
const requiredGroups = [
  'startup-assets', 'grid-rules', 'progress-and-board-clear', 'desktop-run-and-timing',
  'windows-input-and-gestures', 'orientation-settings-and-best', 'board-layout', 'audio-events-and-mix',
];

async function fingerprint(root, file) {
  const digest = createHash('sha256');
  for await (const chunk of createReadStream(file)) digest.update(chunk);
  return { path: path.relative(root, file).split(path.sep).join('/'), sha256: digest.digest('hex') };
}

async function resolveCandidate(root) {
  const bootstrap = path.join(root, `${project}.exe`);
  await fs.access(bootstrap);
  const binaryDirectory = path.join(root, project, 'Binaries', 'Win64');
  const binaries = (await fs.readdir(binaryDirectory)).filter(
    (entry) => entry === `${project}.exe` || entry === `${project}-Win64-Development.exe`,
  );
  if (binaries.length !== 1) throw new Error(`Expected one Win64 Development game binary, found ${binaries.length}`);
  const binary = path.join(binaryDirectory, binaries[0]);
  const pakDirectory = path.join(root, project, 'Content', 'Paks');
  const containers = (await fs.readdir(pakDirectory)).filter((entry) => /\.(pak|utoc|ucas)$/i.test(entry)).sort();
  if (containers.length === 0) throw new Error('The archive has no cooked content containers');
  const files = [bootstrap, binary, ...containers.map((entry) => path.join(pakDirectory, entry))];
  const fingerprints = [];
  for (const file of files) fingerprints.push(await fingerprint(root, file));
  return {
    binary,
    fingerprints,
    identity: `sha256:${createHash('sha256').update(JSON.stringify(fingerprints)).digest('hex')}`,
  };
}

function executeGame(binary, argumentsList) {
  return new Promise((resolve, reject) => {
    let timedOut = false;
    const child = spawn(binary, argumentsList, {
      cwd: path.dirname(binary),
      stdio: ['ignore', 'inherit', 'inherit'],
      windowsHide: true,
    });
    const timer = setTimeout(() => {
      timedOut = true;
      child.kill();
    }, timeoutMs);
    child.once('error', (error) => {
      clearTimeout(timer);
      reject(error);
    });
    child.once('close', (code, signal) => {
      clearTimeout(timer);
      if (timedOut) reject(new Error(`Packaged fixtures exceeded ${timeoutMs / 1000} seconds`));
      else resolve({ code, signal });
    });
  });
}

async function run() {
  const [archiveArgument, evidenceArgument] = process.argv.slice(2);
  if (!archiveArgument || !evidenceArgument) throw new Error('Usage: TestSnakeCandidate.cjs <Win64 archive> <evidence JSON>');
  const root = await fs.realpath(archiveArgument);
  const evidence = path.resolve(evidenceArgument);
  const candidate = await resolveCandidate(root);
  const temporaryParent = path.resolve('Saved', 'GEMS');
  await fs.mkdir(temporaryParent, { recursive: true });
  const scratch = await fs.mkdtemp(path.join(temporaryParent, 'win64-fixtures-'));
  const reportPath = path.join(scratch, 'fixtures.json');
  const userDirectory = path.join(scratch, 'User');
  await fs.mkdir(userDirectory);
  try {
    const startedMs = Date.now();
    const result = await executeGame(candidate.binary, [
      '-SnakeMigrationTests', `-SnakeMigrationReport=${reportPath}`, `-UserDir=${userDirectory}`,
      '-unattended', '-nullrhi', '-nosound', '-NoSplash', '-NoCrashDialog', '-stdout', '-FullStdOutLogOutput',
    ]);
    const reportStat = await fs.stat(reportPath).catch(() => null);
    if (!reportStat || reportStat.mtimeMs < startedMs - 1_000) {
      throw new Error(`No fresh packaged fixture report (exit ${result.code}, signal ${result.signal})`);
    }
    const report = JSON.parse(await fs.readFile(reportPath, 'utf8'));
    const groups = new Map(report.groups.map((group) => [group.id, group]));
    for (const group of report.groups) {
      console.log(`${group.id}: ${group.passed ? 'passed' : 'failed'} (${group.checks} checks)`);
      for (const failure of group.failures) console.error(`  ${failure}`);
    }
    const missing = requiredGroups.filter((group) => !groups.get(group)?.passed || groups.get(group).checks < 1);
    if (result.code !== 0 || report.schema_version !== 1 || !report.passed || missing.length || report.groups.length !== requiredGroups.length) {
      throw new Error(`Packaged fixtures incomplete or failed (exit ${result.code}): ${missing.join(', ')}`);
    }
    const compact = {
      schema_version: 1,
      passed: true,
      archive: path.relative(process.cwd(), root).split(path.sep).join('/'),
      build: 'Win64 Development',
      candidate_revision: candidate.identity,
      binary: path.relative(root, candidate.binary).split(path.sep).join('/'),
      fingerprints: candidate.fingerprints,
      exit_code: result.code,
      execution: 'One packaged game process with NullRHI, no sound, and an isolated native save directory',
      fixture_results: report.groups,
    };
    await fs.mkdir(path.dirname(evidence), { recursive: true });
    await fs.writeFile(evidence, `${JSON.stringify(compact, null, 2)}\n`);
    console.log(`Candidate ${candidate.identity}`);
  } finally {
    if (path.dirname(path.resolve(scratch)) === temporaryParent) await fs.rm(scratch, { recursive: true, force: true });
  }
}

run().catch((error) => {
  console.error(error.stack || error.message);
  process.exitCode = 1;
});
