#!/usr/bin/env python3
"""Build the workbench OpenFOAM intellisense index from the bundled
vscode-openfoam keyword data (data/keywords, derived from OpenFOAM-v2606
tutorials and source) and the bundled vscode-openfoam completion engine.

The output is a compact JSON resource consumed by src/ofintellisense.cpp.

Keyword/vocabulary index (unchanged layout, used for key/value word
completion in the editor):
  {
    "source": "...",
    "generatedBy": "...",
    "files": { "<file basename>": { "keys": [...], "values": [...] } },
    "global": { "keys": [...], "values": [...] }
  }

Keyword -> setting value completion (new, used after `keyword ` in the
editor):
  {
    "settings": {
      "<file basename>": {
        "<keyword>": { "values": [ { "t": "<text>", "d": "<detail>" }, ... ] }
      }
    },
    "globalSettings": {
      "<keyword>": { "values": [ { "t": "<text>", "d": "<detail>" }, ... ] }
    }
  }

Setting values come from two sources, merged per (file, keyword):
  1. The bundled vscode-openfoam completion engine (out/core/completions.js,
     getCompletions) queried at the value position of the keyword.  The
     context is taken from real OpenFOAM-v2606 example/tutorial files (so
     block context such as fvSchemes `ddtSchemes/default` vs
     `divSchemes/default` stays intact) and, for keywords that never occur
     in those files, from synthetic dictionaries built from the context
     paths recorded in the keyword index.  The engine's `detail` string is
     preserved (`d`).
  2. Values observed for the same keyword in the keyword JSON index, as a
     fallback/supplement after the engine candidates.  Pure numbers and
     other non-insertable noise are filtered out.

All lists are deterministic (sorted inputs and explicit tie-breakers) so
regenerating the file yields identical bytes.  The vscode-openfoam files are
only read, never modified.

Run from the project root:
  python tools/generate_openfoam_intellisense.py
  python tools/generate_openfoam_intellisense.py --source ../vscode-openfoam/data/keywords \
      --out src/data/openfoam_intellisense.json
"""
from __future__ import annotations

import argparse
import collections
import json
import os
import re
import subprocess
import sys
import tempfile

IDENT = re.compile(r"^[#A-Za-z_][A-Za-z0-9_.#\-]*$")
VALUE = re.compile(r"^[#A-Za-z_][A-Za-z0-9_.#\-]*$")

# File basenames worth offering context-sensitive completions for.  The key
# index is grouped by the OpenFOAM directory where the file usually lives.
CURATED = {
    "0": [
        "U", "p", "p_rgh", "T", "k", "epsilon", "omega", "nut", "alphat",
        "alpha", "alpha.water", "alpha.air", "alpha.gas", "alpha.liquid",
        "alpha.solid", "alpha.phase1", "alpha.particles", "rho", "phi",
        "C", "CH4", "C7H16", "CO", "CO2", "H2", "H2O", "N2", "O2",
    ],
    "constant": [
        "transportProperties", "turbulenceProperties", "thermophysicalProperties",
        "physicalProperties", "momentumTransport", "g", "dynamicMeshDict",
        "fvOptions", "combustionProperties", "radiationProperties",
        "chemistryProperties", "phaseProperties", "interfacialProperties",
        "surfaceTensionProperties", "mechanicalProperties", "solidProperties",
        "regionProperties",
    ],
    "system": [
        "controlDict", "fvSchemes", "fvSolution", "blockMeshDict",
        "decomposeParDict", "snappyHexMeshDict", "topoSetDict", "setFieldsDict",
        "createPatchDict", "surfaceFeatureExtractDict", "sampleDict", "probes",
        "functions", "mapFieldsDict", "refineMeshDict", "stitchMeshDict",
        "changeDictionaryDict", "createBafflesDict",
    ],
}

MAX_KEYS_PER_FILE = 160
MAX_VALUES_PER_FILE = 80
MAX_TOTAL_PER_FILE = 240
MAX_GLOBAL_KEYS = 450
MAX_GLOBAL_VALUES = 280
MAX_SOURCE_FILES_PER_KEY = 4

# --- keyword -> setting value completion -----------------------------------
# Per-keyword cap on candidate values.  `application` (all solvers +
# utilities) and `type` (every boundary condition in the knowledge base,
# ~260 entries) keep their full engine lists so that important values such
# as zeroGradient or wall functions are not cut off; everything else is
# capped at MAX_SETTING_VALUES.
MAX_SETTING_VALUES = 160
SETTING_VALUE_LIMITS = {
    "application": 320,
    "type": 300,
}
MAX_GLOBAL_SETTING_VALUES = 160
GLOBAL_SETTING_VALUE_LIMITS = {
    "application": 320,
    "type": 300,
}
MAX_DETAIL_CHARS = 80
MAX_LABEL_CHARS = 80
# How many example files per file key are fed to the real-file scan.  The
# engine's value candidates are context based rather than per-file, so an
# evenly spread sample of the recorded examples is enough.
MAX_EXAMPLE_FILES = 80
# How many recorded context paths per keyword are replayed as synthetic
# dictionaries (e.g. fvSchemes `default` in ddtSchemes, gradSchemes,
# divSchemes, laplacianSchemes, interpolationSchemes, snGradSchemes).
MAX_KEYWORD_PATHS = 12

NUMERIC_VALUE = re.compile(r"^[+-]?(?:\d+\.?\d*|\.\d+)(?:[eE][+-]?\d+)?$")
# One to eight plain tokens; rejects semicolons, braces, quotes, backslashes.
SAFE_OBSERVED_VALUE = re.compile(r"^[^\s;{}\"'\\]+(?: [^\s;{}\"'\\]+){0,7}$")
# Context path segments recorded in the keyword index, e.g.
# `boundaryField/{patch}/type` or `ddtSchemes/default`.
SAFE_PATH_SEGMENT = re.compile(r"^[A-Za-z_][A-Za-z0-9_.#\-]*(?:\{[A-Za-z_][A-Za-z0-9_]*\})?$")
# Entry leaves, including indexed divergence keys such as `div(phi,U)`.
SAFE_KEYWORD = re.compile(r"^[A-Za-z_][A-Za-z0-9_.#\-]*(?:\([A-Za-z0-9_,.\- ]+\))?$")
# Characters that never belong in a keyword argument of a value lookup.
BAD_KEYWORD_CHARS = set("|?[]+{}/;\"'\\ \t")


def leaf_name(path: str) -> str | None:
    if not path:
        return None
    leaf = path.rsplit("/", 1)[-1]
    return leaf if IDENT.match(leaf) else None


def load_manifest(root: str) -> dict:
    with open(os.path.join(root, "manifest.json"), encoding="utf-8") as handle:
        return json.load(handle)


def read_entries(root: str, file_info: dict) -> list[dict]:
    path = os.path.join(root, file_info["output"])
    try:
        with open(path, encoding="utf-8") as handle:
            data = json.load(handle)
    except (OSError, ValueError):
        return []
    entries = data.get("entries", [])
    return entries if isinstance(entries, list) else []


def skip_index_entry(path_text: str) -> bool:
    # DebugSwitches and the "_" variant-scoped blocks are noise for
    # interactive completion.
    return path_text.startswith("DebugSwitches") or path_text.startswith("_$")


def collect_file(root: str, file_info: dict, keys: collections.Counter,
                 values: collections.Counter) -> None:
    for entry in read_entries(root, file_info):
        path_text = entry.get("path") or ""
        if skip_index_entry(path_text):
            continue
        key = leaf_name(path_text)
        if not key:
            continue
        occurrences = int(entry.get("occurrences", 0) or 1)
        keys[key] += occurrences
        for value_info in entry.get("values", []) or []:
            value = str(value_info.get("value", "")).strip()
            if VALUE.match(value):
                values[value] += int(value_info.get("occurrences", 0) or 1)


def select_sources(manifest: dict, category: str, basename: str) -> list[dict]:
    """Same keyword source selection as the vocabulary index has always used."""
    info = manifest.get("categories", {}).get(category, {})
    entries = info.get("files", [])
    matches = [f for f in entries if f["fileKey"].split("/")[-1] == basename]
    if not matches:
        return []
    exact = [f for f in matches if f["fileKey"] == basename]
    return exact if exact else matches[:MAX_SOURCE_FILES_PER_KEY]


# --- setting-value data helpers --------------------------------------------
def setting_leaf(path_text: str) -> str | None:
    """Entry leaf usable as a setting keyword (allows div(phi,U) style keys)."""
    if not path_text:
        return None
    leaf = path_text.rsplit("/", 1)[-1]
    if not leaf or leaf.startswith("#") or leaf.startswith("$") or leaf.startswith("_"):
        return None
    return leaf if SAFE_KEYWORD.match(leaf) else None


def safe_context_path(path_text: str) -> bool:
    """Whether a recorded context path can be replayed as a synthetic dict."""
    segments = path_text.split("/")
    if len(segments) < 2:
        # Top-level entries are synthetically replayed too (e.g. application).
        pass
    for segment in segments:
        if segment.startswith("_") or segment == "DebugSwitches":
            return False
        if not SAFE_PATH_SEGMENT.match(segment):
            return False
    return True


def normalize_observed_value(raw: object) -> str:
    return " ".join(str(raw if raw is not None else "").split())


def usable_observed_value(value: str) -> bool:
    """Filter noise from observed values: numbers, lists, templates, paths."""
    if not value or len(value) > MAX_LABEL_CHARS:
        return False
    if NUMERIC_VALUE.match(value):
        return False
    if value.startswith("#") or value.startswith("$") or "$" in value:
        return False
    if "//" in value or "/*" in value or "*/" in value:
        return False
    if "{" in value or "}" in value:
        return False
    return bool(SAFE_OBSERVED_VALUE.match(value))


def collect_setting_sources(root: str, file_infos: list[dict]):
    """Collect observed values, synthetic context paths and real examples."""
    observed: dict[str, collections.Counter] = collections.defaultdict(collections.Counter)
    paths: dict[str, list[str]] = collections.defaultdict(list)
    allowed: set[str] = set()
    examples: set[str] = set()

    for file_info in file_infos:
        for entry in read_entries(root, file_info):
            raw_path = entry.get("path") or ""
            if skip_index_entry(raw_path):
                continue
            for example in entry.get("examples", []) or []:
                if isinstance(example, str) and example.strip():
                    examples.add(example.strip())
            keyword = str(entry.get("keyword") or entry.get("key") or "").strip()
            if keyword and not any(ch in keyword for ch in BAD_KEYWORD_CHARS):
                allowed.add(keyword)

            segments = raw_path.split("/") if raw_path else []
            # Variant scopes such as `_simpleFoam/...` are skipped for
            # setting values (they are not part of the real dictionary).
            if any(seg.startswith("_") or seg == "DebugSwitches" for seg in segments):
                continue
            leaf = setting_leaf(raw_path)
            if not leaf:
                continue
            for value_info in entry.get("values", []) or []:
                value = normalize_observed_value(value_info.get("value", ""))
                if usable_observed_value(value):
                    observed[leaf][value] += int(value_info.get("occurrences", 0) or 1)
            if safe_context_path(raw_path) and raw_path not in paths[leaf]:
                paths[leaf].append(raw_path)

    # Prefer the recorded contexts that are recorded most often?  The index
    # keeps paths in a stable order already; sort by depth then name so the
    # primary (shallowest) blocks are replayed first.
    for leaf, items in paths.items():
        items.sort(key=lambda p: (p.count("/"), p))
        del items[MAX_KEYWORD_PATHS:]

    example_list = sorted(examples)
    if len(example_list) > MAX_EXAMPLE_FILES:
        # Evenly spread sample; deterministic and covers the alphabet evenly.
        example_list = [example_list[i * len(example_list) // MAX_EXAMPLE_FILES]
                        for i in range(MAX_EXAMPLE_FILES)]
    return observed, paths, sorted(allowed), example_list


def clean_detail(detail: object) -> str:
    text = " ".join(str(detail if detail is not None else "").split())
    if len(text) > MAX_DETAIL_CHARS:
        text = text[:MAX_DETAIL_CHARS].rstrip()
    return text


def build_value_entry(items: list[dict], observed: collections.Counter,
                      keyword: str) -> list[dict]:
    limit = SETTING_VALUE_LIMITS.get(keyword, MAX_SETTING_VALUES)
    out: list[dict] = []
    seen: set[str] = set()
    for item in items or []:
        if not isinstance(item, dict):
            continue
        text = " ".join(str(item.get("t", "")).split())
        if not text or len(text) > MAX_LABEL_CHARS or text in seen:
            continue
        seen.add(text)
        detail = clean_detail(item.get("d", ""))
        out.append({"t": text, "d": detail})
        if len(out) >= limit:
            break
    # Observed values supplement the engine candidates, most frequent first.
    # When the engine already supplied candidates, only keep observed values
    # seen at least twice: one-off tutorial-specific names (mesh names, nested
    # sub-dictionary types, ...) are noise there.  Keywords without any engine
    # candidates keep every usable observed value, even a single occurrence.
    has_engine = bool(out)
    for text, count in sorted(observed.items(), key=lambda kv: (-kv[1], kv[0])):
        if len(out) >= limit:
            break
        if text in seen:
            continue
        if has_engine and count < 2:
            continue
        seen.add(text)
        out.append({"t": text, "d": ""})
    return out


def merge_settings(file_keys: list[str], files: dict,
                   engine: dict, observed_by_file: dict) -> tuple[dict, dict]:
    """Build settings[file] and globalSettings from engine + observed data."""
    settings: dict[str, dict] = {}
    for file_key in file_keys:
        indexed = files.get(file_key, {}).get("keys", [])
        engine_map = engine.get(file_key, {})
        observed_map = observed_by_file.get(file_key, {})
        observed_map = {k: v for k, v in observed_map.items()
                        if k and not k.startswith("#") and not k.startswith("$")}

        ordered: list[str] = []
        seen: set[str] = set()
        for keyword in indexed:
            if keyword and keyword not in seen:
                seen.add(keyword)
                ordered.append(keyword)
        for keyword in sorted(set(engine_map) | set(observed_map)):
            if keyword not in seen:
                seen.add(keyword)
                ordered.append(keyword)

        keyword_map: dict[str, dict] = {}
        for keyword in ordered:
            if keyword.startswith("#") or keyword.startswith("$"):
                continue
            values = build_value_entry(engine_map.get(keyword, []),
                                       observed_map.get(keyword, collections.Counter()),
                                       keyword)
            if values:
                keyword_map[keyword] = {"values": values}
        if keyword_map:
            settings[file_key] = keyword_map

    # Cross-file fallback for files that are not in the index.  Candidates
    # are ranked by how many files they occur in (so e.g. the boundary
    # conditions in `type` come first), then by first appearance.
    weights: dict[str, collections.Counter] = collections.defaultdict(collections.Counter)
    first_seen: dict[str, dict[str, tuple[int, str]]] = collections.defaultdict(dict)
    for _file_key, keyword_map in settings.items():
        for keyword, entry in keyword_map.items():
            for item in entry["values"]:
                text = item["t"]
                weights[keyword][text] += 1
                if text not in first_seen[keyword]:
                    first_seen[keyword][text] = (len(first_seen[keyword]), item.get("d", ""))
    global_settings: dict[str, dict] = {}
    for keyword in sorted(weights):
        limit = GLOBAL_SETTING_VALUE_LIMITS.get(keyword, MAX_GLOBAL_SETTING_VALUES)
        ranked = sorted(first_seen[keyword].items(),
                        key=lambda kv: (-weights[keyword][kv[0]], kv[1][0]))
        values = [{"t": text, "d": detail} for text, (_order, detail) in ranked[:limit]]
        if values:
            global_settings[keyword] = {"values": values}
    return settings, global_settings


# --- vscode-openfoam completion engine bridge ------------------------------
# The helper below is executed with Node.  It loads the compiled extension
# (out/core/{dict,catalog,knowledge,completions}.js) and returns, for every
# file key and keyword, the value candidates produced by getCompletions().
ENGINE_HELPER_JS = r"""'use strict';
// Extract keyword -> value candidates from the bundled vscode-openfoam
// completion engine for tools/generate_openfoam_intellisense.py.
// Reads the job JSON in argv[2] and writes {engine, stats} to job.outPath.
// The vscode-openfoam files are only read, never modified.
const fs = require('fs');
const path = require('path');

const job = JSON.parse(fs.readFileSync(process.argv[2], 'utf8'));
const dict = require(path.join(job.engineDir, 'dict'));
const catalog = require(path.join(job.engineDir, 'catalog'));
const knowledgeMod = require(path.join(job.engineDir, 'knowledge'));
const completions = require(path.join(job.engineDir, 'completions'));
const knowledge = knowledgeMod.withSourceRoot(knowledgeMod.loadKnowledge(), job.sourceRoot);

function clean(text) {
    return String(text == null ? '' : text).replace(/\s+/g, ' ').trim();
}

function isAmbiguousTypeFallback(keyword, items) {
    // Outside boundaryField/functions/solvers and the known dictionary
    // families the engine's `type` branch falls back to every known type
    // (2168 classes).  That list is not a useful value completion, so skip
    // those ambiguous contexts.
    return keyword === 'type' && Array.isArray(items) && items.length > 600;
}

function addCandidates(target, items, stats, bucket, keyword) {
    if (!Array.isArray(items))
        return;
    if (isAmbiguousTypeFallback(keyword, items)) {
        stats.ambiguousTypeSkipped = (stats.ambiguousTypeSkipped || 0) + 1;
        return;
    }
    for (const item of items) {
        if (!item || typeof item.label !== 'string')
            continue;
        const kind = item.kind || '';
        // A value position can also return key/patch/variable entries in odd
        // contexts (e.g. an entry with no value at all); only keep values and
        // snippets, which are insertable setting values.
        if (kind !== 'value' && kind !== 'snippet')
            continue;
        const label = clean(item.label);
        if (!label || label.length > 80)
            continue;
        if (target.seen.has(label))
            continue;
        target.seen.add(label);
        let detail = clean(item.detail);
        if (detail.length > 80)
            detail = detail.slice(0, 80).trim();
        target.items.push(detail ? { t: label, d: detail } : { t: label });
        stats[bucket + 'Candidates'] = (stats[bucket + 'Candidates'] || 0) + 1;
    }
}

function targetFor(engine, key, keyword) {
    let keywordMap = engine[key];
    if (!keywordMap)
        keywordMap = engine[key] = {};
    let target = keywordMap[keyword];
    if (!target)
        target = keywordMap[keyword] = { items: [], seen: new Set() };
    return target;
}

function resolveExample(rel) {
    for (const root of job.exampleRoots || []) {
        const candidate = path.join(root, rel);
        try {
            if (fs.statSync(candidate).isFile())
                return candidate;
        }
        catch (err) {
            // try the next root
        }
    }
    return null;
}

function skipBlockKey(key) {
    // Variant-scoped blocks (_simpleFoam, _$), debug switches and the
    // FoamFile header are noise for value completion.
    return key === 'DebugSwitches' || key === 'FoamFile' || key.startsWith('_');
}

function walkEntries(entries, onEntry) {
    for (const entry of entries || []) {
        if (!entry)
            continue;
        if (entry.kind === 'entry')
            onEntry(entry);
        else if (entry.kind === 'block') {
            if (skipBlockKey(entry.key || ''))
                continue;
            if (entry.block && Array.isArray(entry.block.entries))
                walkEntries(entry.block.entries, onEntry);
        }
    }
}

const engine = {};
const stats = {
    exampleFiles: 0,
    exampleFilesMissing: 0,
    exampleFilesUnreadable: 0,
    realQueries: 0,
    realCandidates: 0,
    syntheticQueries: 0,
    syntheticCandidates: 0,
    fileMs: {},
    warnings: [],
};

// 1. Real OpenFOAM example/tutorial files: query every matching entry at its
//    value position so the engine sees the actual block context.
for (const fileKey of Object.keys(job.files)) {
    engine[fileKey] = {};
    const spec = job.files[fileKey];
    const allowed = new Set(spec.allowedKeywords || []);
    const fileStart = Date.now();
    for (const rel of spec.examples || []) {
        const full = resolveExample(rel);
        if (!full) {
            stats.exampleFilesMissing += 1;
            continue;
        }
        let text;
        try {
            text = fs.readFileSync(full, 'utf8');
        }
        catch (err) {
            stats.exampleFilesUnreadable += 1;
            continue;
        }
        let parsed;
        let family;
        try {
            parsed = dict.parseDict(text);
            family = catalog.familyOfPath(full, parsed.foamFile && parsed.foamFile.class);
        }
        catch (err) {
            stats.exampleFilesUnreadable += 1;
            continue;
        }
        stats.exampleFiles += 1;
        const baseInput = {
            text,
            filePath: full,
            parsed,
            family,
            knowledge,
            sourceRoot: knowledge.sourceRoot,
        };
        walkEntries(parsed.entries, (entry) => {
            const keyword = entry.key;
            if (!keyword || keyword.startsWith('#') || keyword.startsWith('$'))
                return;
            if (allowed.size > 0 && !allowed.has(keyword))
                return;
            let offset = entry.valueStart;
            if (offset == null)
                offset = Math.min(text.length, entry.keyEnd + 1);
            let items;
            try {
                items = completions.getCompletions({ ...baseInput, offset });
            }
            catch (err) {
                return;
            }
            stats.realQueries += 1;
            if (items && items.length > 0)
                addCandidates(targetFor(engine, fileKey, keyword), items, stats, 'real', keyword);
        });
    }
    stats.fileMs[fileKey] = Date.now() - fileStart;
}

// 2. Synthetic dictionaries from the context paths recorded in the keyword
//    index, used for keywords that never occur in the example files.
function placeholder(segment) {
    return segment.replace(/\{([A-Za-z_][A-Za-z0-9_]*)\}/g, (match, name) => {
        const lower = name.toLowerCase();
        if (lower === 'patch')
            return 'patch';
        if (lower === 'solver')
            return 'solver';
        if (lower === 'function' || lower === 'func')
            return 'func';
        if (lower === 'field')
            return 'field';
        if (lower === 'region')
            return 'region';
        return name;
    });
}

function syntheticText(fileKey, category, keyword, contextPath) {
    const segments = contextPath.split('/');
    // The last segment is the entry itself; earlier segments are the blocks
    // that contain it.
    const blocks = segments.slice(0, -1).map(placeholder);
    let indent = '';
    let body = '';
    for (const block of blocks) {
        body += indent + block + '\n' + indent + '{\n';
        indent += '    ';
    }
    body += indent + keyword + ' ;\n';
    for (let i = blocks.length - 1; i >= 0; i -= 1) {
        indent = indent.slice(4);
        body += indent + '}\n';
    }
    const cls = category === '0' ? 'volVectorField' : 'dictionary';
    const header = 'FoamFile\n{\n    version 2.0;\n    format ascii;\n    class ' + cls +
        ';\n    object ' + fileKey + ';\n}\n';
    return header + body;
}

const syntheticRoot = 'D:/__openfoam_workbench__';
for (const fileKey of Object.keys(job.files)) {
    const spec = job.files[fileKey];
    const category = spec.category || 'system';
    const dir = category === '0' ? '0' : category;
    const syntheticFile = syntheticRoot + '/' + dir + '/' + fileKey;
    const keywords = spec.keywords || {};
    for (const keyword of Object.keys(keywords)) {
        for (const contextPath of keywords[keyword] || []) {
            const text = syntheticText(fileKey, category, keyword, contextPath);
            const marker = keyword + ' ;';
            const at = text.lastIndexOf(marker);
            if (at < 0)
                continue;
            const offset = at + keyword.length + 1;
            const parsed = dict.parseDict(text);
            const family = catalog.familyOfPath(syntheticFile, parsed.foamFile && parsed.foamFile.class);
            let items;
            try {
                items = completions.getCompletions({
                    text,
                    offset,
                    filePath: syntheticFile,
                    parsed,
                    family,
                    knowledge,
                    sourceRoot: knowledge.sourceRoot,
                });
            }
            catch (err) {
                continue;
            }
            stats.syntheticQueries += 1;
            if (items && items.length > 0)
                addCandidates(targetFor(engine, fileKey, keyword), items, stats, 'synthetic', keyword);
        }
    }
}

// Convert the internal {items, seen} targets into plain arrays.
const out = {};
for (const fileKey of Object.keys(engine)) {
    out[fileKey] = {};
    for (const keyword of Object.keys(engine[fileKey])) {
        const target = engine[fileKey][keyword];
        if (target.items.length > 0)
            out[fileKey][keyword] = target.items;
    }
}

fs.writeFileSync(job.outPath, JSON.stringify({ engine: out, stats }), 'utf8');
"""


def run_engine(engine_dir: str, node: str, example_roots: list[str],
               source_root: str, files: dict, jobs: dict) -> tuple[dict, dict]:
    """Run the bundled vscode-openfoam completion engine via Node.

    Returns (engine, stats) where engine is {fileKey: {keyword: [{t, d}]}}.
    """
    with tempfile.TemporaryDirectory(prefix="of-intellisense-") as tmp:
        helper = os.path.join(tmp, "extract_engine.js")
        job_path = os.path.join(tmp, "job.json")
        out_path = os.path.join(tmp, "engine.json")
        with open(helper, "w", encoding="utf-8", newline="\n") as handle:
            handle.write(ENGINE_HELPER_JS)
        job = {
            "engineDir": engine_dir,
            "sourceRoot": source_root,
            "exampleRoots": example_roots,
            "outPath": out_path,
            "files": {},
        }
        for file_key, spec in jobs.items():
            job["files"][file_key] = {
                "category": spec["category"],
                "examples": spec["examples"],
                "allowedKeywords": spec["allowedKeywords"],
                "keywords": spec["keywords"],
            }
        with open(job_path, "w", encoding="utf-8", newline="\n") as handle:
            json.dump(job, handle, ensure_ascii=False)
        try:
            result = subprocess.run([node, helper, job_path], capture_output=True,
                                    text=True, encoding="utf-8", errors="replace")
        except OSError as exc:
            raise RuntimeError(f"could not run Node ({node}): {exc}") from exc
        if result.returncode != 0:
            raise RuntimeError("vscode-openfoam engine helper failed:\n"
                               + (result.stderr or result.stdout or "").strip())
        if not os.path.isfile(out_path):
            raise RuntimeError("vscode-openfoam engine helper produced no output:\n"
                               + (result.stderr or result.stdout or "").strip())
        with open(out_path, encoding="utf-8") as handle:
            payload = json.load(handle)
    engine = payload.get("engine", {})
    stats = payload.get("stats", {})
    return engine, stats


def locate_paths(args, script_dir: str) -> dict:
    """Resolve source/engine/tutorial roots deterministically."""
    project_root = os.path.normpath(os.path.join(script_dir, ".."))
    repo_root = os.path.normpath(os.path.join(project_root, ".."))

    source_root = os.path.abspath(args.source)
    engine_dir = os.path.abspath(args.engine) if args.engine else os.path.join(
        repo_root, "vscode-openfoam", "out", "core")

    if args.tutorials:
        tutorials_root = os.path.abspath(args.tutorials)
    else:
        tutorials_root = ""
        for candidate in (os.path.join(repo_root, "OpenFOAM-v2606", "tutorials"),
                          os.path.join("D:\\3.OpenFOAM\\0.OpenFOAM",
                                       "OpenFOAM-v2606", "tutorials")):
            if os.path.isdir(candidate):
                tutorials_root = candidate
                break

    of_root = ""
    if tutorials_root:
        of_root = os.path.dirname(tutorials_root)
        if os.path.basename(of_root).lower() == "tutorials":
            of_root = os.path.dirname(of_root)
    if not of_root:
        for candidate in (os.path.join(repo_root, "OpenFOAM-v2606"),
                          os.path.join("D:\\3.OpenFOAM\\0.OpenFOAM", "OpenFOAM-v2606")):
            if os.path.isdir(candidate):
                of_root = candidate
                break

    example_roots: list[str] = []
    for candidate in (repo_root, of_root, os.path.dirname(of_root) if of_root else "",
                      tutorials_root):
        if candidate and candidate not in example_roots:
            example_roots.append(candidate)
    return {
        "project_root": project_root,
        "repo_root": repo_root,
        "source_root": source_root,
        "engine_dir": engine_dir,
        "tutorials_root": tutorials_root,
        "of_root": of_root,
        "example_roots": example_roots,
    }


def build(source_root: str, engine_dir: str, node: str, example_roots: list[str],
          source_root_for_engine: str, tutorial_root: str) -> tuple[dict, dict]:
    manifest = load_manifest(source_root)
    all_keys: collections.Counter = collections.Counter()
    all_values: collections.Counter = collections.Counter()
    files: dict[str, dict[str, list[str]]] = {}
    jobs: dict[str, dict] = {}
    observed_by_file: dict[str, dict] = {}
    file_keys: list[str] = []

    for category, basenames in CURATED.items():
        for basename in basenames:
            sources = select_sources(manifest, category, basename)
            if not sources:
                continue
            file_keys.append(basename)
            keys: collections.Counter = collections.Counter()
            values: collections.Counter = collections.Counter()
            for file_info in sources:
                collect_file(source_root, file_info, keys, values)
            key_words: list[str] = []
            for key, _ in keys.most_common(MAX_KEYS_PER_FILE):
                key_words.append(key)
            value_words: list[str] = []
            for value, _ in values.most_common(MAX_VALUES_PER_FILE):
                if value not in key_words and value not in value_words:
                    value_words.append(value)
            # MAX_KEYS_PER_FILE + MAX_VALUES_PER_FILE already caps the total.
            files[basename] = {"keys": key_words[:MAX_KEYS_PER_FILE],
                               "values": value_words[:MAX_VALUES_PER_FILE]}
            all_keys.update(keys)
            all_values.update(values)

            observed, paths, allowed, examples = collect_setting_sources(source_root, sources)
            observed_by_file[basename] = observed
            jobs[basename] = {
                "category": category,
                "examples": examples,
                "allowedKeywords": allowed,
                "keywords": {k: paths[k] for k in sorted(paths)},
            }

    global_keys: list[str] = []
    for key, _ in all_keys.most_common(MAX_GLOBAL_KEYS):
        global_keys.append(key)
    global_values: list[str] = []
    for value, _ in all_values.most_common(MAX_GLOBAL_VALUES):
        if value not in global_keys and value not in global_values:
            global_values.append(value)

    engine, engine_stats = run_engine(engine_dir, node, example_roots,
                                      source_root_for_engine, files, jobs)
    settings, global_settings = merge_settings(file_keys, files, engine, observed_by_file)
    engine_stats["tutorialRoot"] = tutorial_root

    payload = {
        "source": "OpenFOAM-v2606 keyword index from the bundled vscode-openfoam extension (data/keywords)",
        "generatedBy": "tools/generate_openfoam_intellisense.py",
        "files": files,
        "global": {"keys": global_keys, "values": global_values},
        "settings": settings,
        "globalSettings": global_settings,
    }
    return payload, engine_stats


def build_from_args(args, script_dir: str) -> tuple[dict, dict, dict]:
    paths = locate_paths(args, script_dir)
    source_root = paths["source_root"]
    if not os.path.isfile(os.path.join(source_root, "manifest.json")):
        raise SystemExit(f"Keyword manifest not found: {source_root}")
    if not os.path.isdir(paths["engine_dir"]):
        raise SystemExit("vscode-openfoam completion engine not found: "
                         + paths["engine_dir"])
    payload, stats = build(source_root, paths["engine_dir"], args.node,
                           paths["example_roots"],
                           paths["of_root"] or paths["repo_root"],
                           paths["tutorials_root"])
    return payload, stats, paths


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    default_source = os.path.normpath(
        os.path.join(os.path.dirname(__file__), "..", "..", "vscode-openfoam", "data", "keywords"))
    default_out = os.path.normpath(
        os.path.join(os.path.dirname(__file__), "..", "src", "data", "openfoam_intellisense.json"))
    default_engine = os.path.normpath(
        os.path.join(os.path.dirname(__file__), "..", "..", "vscode-openfoam", "out", "core"))
    parser.add_argument("--source", default=default_source,
                        help="vscode-openfoam data/keywords directory")
    parser.add_argument("--out", default=default_out, help="output JSON path")
    parser.add_argument("--engine", default=default_engine,
                        help="vscode-openfoam out/core directory (compiled completion engine)")
    parser.add_argument("--tutorials", default="",
                        help="OpenFOAM tutorials directory used for real-file contexts")
    parser.add_argument("--node", default="node", help="Node.js executable")
    args = parser.parse_args()

    script_dir = os.path.dirname(os.path.abspath(__file__))
    payload, stats, paths = build_from_args(args, script_dir)

    out_path = os.path.abspath(args.out)
    os.makedirs(os.path.dirname(out_path), exist_ok=True)
    with open(out_path, "w", encoding="utf-8", newline="\n") as handle:
        json.dump(payload, handle, ensure_ascii=False, separators=(",", ":"))
        handle.write("\n")

    size = os.path.getsize(out_path)
    n_keys = sum(len(v["keys"]) for v in payload["files"].values())
    n_values = sum(len(v["values"]) for v in payload["files"].values())
    n_global = len(payload["global"]["keys"]) + len(payload["global"]["values"])
    n_setting_files = len(payload["settings"])
    n_setting_keys = sum(len(v) for v in payload["settings"].values())
    n_setting_values = sum(len(entry["values"]) for v in payload["settings"].values()
                           for entry in v.values())
    n_global_keys = len(payload["globalSettings"])
    n_global_values = sum(len(v["values"]) for v in payload["globalSettings"].values())
    print(f"Wrote {out_path}")
    print(f"  files: {len(payload['files'])}  global words: {n_global}  "
          f"file words: {n_keys + n_values}  bytes: {size}")
    print(f"  settings: files={n_setting_files} keywords={n_setting_keys} "
          f"values={n_setting_values}  globalSettings: keywords={n_global_keys} "
          f"values={n_global_values}")
    print(f"  engine: examples={stats.get('exampleFiles', 0)} "
          f"(missing {stats.get('exampleFilesMissing', 0)}) "
          f"realQueries={stats.get('realQueries', 0)} "
          f"syntheticQueries={stats.get('syntheticQueries', 0)} "
          f"ambiguousTypeSkipped={stats.get('ambiguousTypeSkipped', 0)}")
    if not paths["tutorials_root"]:
        print("  note: no OpenFOAM tutorials tree found; only synthetic contexts were used")
    return 0


if __name__ == "__main__":
    sys.exit(main())
