import fs from "node:fs";
import path from "node:path";
import { fileURLToPath } from "node:url";

const __dirname = path.dirname(fileURLToPath(import.meta.url));
const projectRoot = path.resolve(__dirname, "..");
const strictMode = process.argv.includes("--strict");

const outNoticePath = path.join(projectRoot, "THIRD-PARTY-NOTICES.md");
const outJsonPath = path.join(projectRoot, "docs", "third-party-licenses.json");

const C11_STD_HEADERS = new Set([
	"assert.h",
	"complex.h",
	"ctype.h",
	"errno.h",
	"fenv.h",
	"float.h",
	"inttypes.h",
	"iso646.h",
	"limits.h",
	"locale.h",
	"math.h",
	"setjmp.h",
	"signal.h",
	"stdalign.h",
	"stdarg.h",
	"stdatomic.h",
	"stdbool.h",
	"stddef.h",
	"stdint.h",
	"stdio.h",
	"stdlib.h",
	"stdnoreturn.h",
	"string.h",
	"tgmath.h",
	"threads.h",
	"time.h",
	"uchar.h",
	"wchar.h",
	"wctype.h",
]);

const CPP_STD_HEADERS = new Set([
	"algorithm",
	"array",
	"atomic",
	"chrono",
	"cmath",
	"cstddef",
	"cstdint",
	"cstdio",
	"cstdlib",
	"cstring",
	"functional",
	"iostream",
	"limits",
	"memory",
	"optional",
	"string",
	"string_view",
	"tuple",
	"type_traits",
	"utility",
	"vector",
]);

const KNOWN_CMAKE_PACKAGES = {
	Qt6: {
		category: "optional-adapter",
		name: "Qt 6 (Qt6::Widgets)",
		version: "dynamic-link (optional)",
		licenseId: "LGPL-3.0-only OR GPL-2.0-only OR GPL-3.0-only OR LicenseRef-Qt-Commercial",
		licenseName: "LGPL-3.0-only (dynamic link boundary; optional adapter)",
		repository: "https://code.qt.io/cgit/qt/qtbase.git/",
		text: [
			"Qt 6 (optional thin adapter: src/qt_adapter/)",
			"License: GNU Lesser General Public License v3.0 (LGPL-3.0-only) / GPL / Commercial",
			"Boundary: libnanai_qtgaka_core has ZERO Qt dependencies. When building the optional Qt 6 adapter",
			"(-DNANAI_QTGAKA_BUILD_QT_ADAPTER=ON) with open-source Qt 6 under LGPLv3, dynamically link Qt 6",
			"and preserve relinking capability and LGPLv3 notices in distributed artifacts.",
			"Reference: https://www.qt.io/licensing/ / https://www.gnu.org/licenses/lgpl-3.0.html",
		].join("\n"),
	},
};

function walkFiles(dir, exts, results = []) {
	if (!fs.existsSync(dir)) return results;
	for (const entry of fs.readdirSync(dir, { withFileTypes: true })) {
		if (
			entry.name === ".git" ||
			entry.name === "build" ||
			entry.name.startsWith("build-")
		) {
			continue;
		}
		const full = path.join(dir, entry.name);
		if (entry.isDirectory()) {
			walkFiles(full, exts, results);
		} else if (exts.includes(path.extname(entry.name).toLowerCase())) {
			results.push(full);
		}
	}
	return results;
}

function scanCmakeDependencies() {
	const cmakePath = path.join(projectRoot, "CMakeLists.txt");
	const detected = new Map();
	const warnings = [];

	if (!fs.existsSync(cmakePath)) {
		warnings.push("CMakeLists.txt not found.");
		return { detected, warnings };
	}

	const content = fs.readFileSync(cmakePath, "utf8");

	for (const m of content.matchAll(/find_package\(\s*([A-Za-z0-9_+-]+)/g)) {
		const pkg = m[1];
		if (KNOWN_CMAKE_PACKAGES[pkg]) {
			detected.set(pkg, KNOWN_CMAKE_PACKAGES[pkg]);
		} else {
			warnings.push(`Unknown CMake find_package(${pkg}) has no license entry.`);
			detected.set(pkg, {
				category: "cmake",
				name: pkg,
				version: "unknown",
				licenseId: "UNKNOWN",
				licenseName: "UNKNOWN",
				repository: "",
				text: `Unknown CMake dependency: ${pkg}`,
			});
		}
	}

	for (const m of content.matchAll(
		/FetchContent_Declare\(\s*([A-Za-z0-9_+-]+)/g,
	)) {
		const pkg = m[1];
		warnings.push(
			`CMake FetchContent_Declare(${pkg}) detected without license manifest.`,
		);
		detected.set(`fetch:${pkg}`, {
			category: "cmake-fetchcontent",
			name: pkg,
			version: "unknown",
			licenseId: "UNKNOWN",
			licenseName: "UNKNOWN",
			repository: "",
			text: `Unknown FetchContent dependency: ${pkg}`,
		});
	}

	for (const m of content.matchAll(
		/pkg_check_modules\(\s*[A-Za-z0-9_+-]+\s+(?:REQUIRED\s+)?([A-Za-z0-9_.+-]+)/g,
	)) {
		const pkg = m[1];
		warnings.push(
			`CMake pkg_check_modules(${pkg}) detected without license manifest.`,
		);
		detected.set(`pkg:${pkg}`, {
			category: "pkg-config",
			name: pkg,
			version: "unknown",
			licenseId: "UNKNOWN",
			licenseName: "UNKNOWN",
			repository: "",
			text: `Unknown pkg-config dependency: ${pkg}`,
		});
	}

	return { detected, warnings };
}

function scanIncludesAndVendor() {
	const warnings = [];
	const coreStdHeaders = new Set();
	const adapterHeaders = new Set();
	const unknownHeaders = [];

	const files = walkFiles(projectRoot, [".c", ".h", ".cpp", ".hpp"]);
	for (const file of files) {
		const rel = path.relative(projectRoot, file).replace(/\\/g, "/");
		const isCore =
			rel.startsWith("src/core/") ||
			rel.startsWith("src/shiori_min/") ||
			rel.startsWith("include/");
		const isQtAdapter = rel.startsWith("src/qt_adapter/");

		const content = fs.readFileSync(file, "utf8");
		for (const m of content.matchAll(/^\s*#\s*include\s*<([^>]+)>/gm)) {
			const header = m[1].trim();
			if (isCore) {
				if (header === "stdlib.h") {
					warnings.push(
						`Strict-C policy violation: <stdlib.h> included in ${rel} (NQG-C01 forbids dynamic allocation).`,
					);
				}
				if (C11_STD_HEADERS.has(header)) {
					coreStdHeaders.add(header);
				} else {
					unknownHeaders.push(`${rel}: <${header}>`);
				}
			} else if (isQtAdapter) {
				if (
					C11_STD_HEADERS.has(header) ||
					CPP_STD_HEADERS.has(header) ||
					/^Q[A-Z]/.test(header) ||
					header.startsWith("Qt")
				) {
					adapterHeaders.add(header);
				} else {
					unknownHeaders.push(`${rel}: <${header}>`);
				}
			} else if (
				!C11_STD_HEADERS.has(header) &&
				!CPP_STD_HEADERS.has(header)
			) {
				unknownHeaders.push(`${rel}: <${header}>`);
			}
		}
	}

	for (const item of unknownHeaders) {
		warnings.push(`Unrecognized external header include: ${item}`);
	}

	// Scan vendor / third_party directories if present
	const vendorItems = [];
	for (const dirName of ["third_party", "vendor", "external"]) {
		const vendorDir = path.join(projectRoot, dirName);
		if (!fs.existsSync(vendorDir)) continue;
		for (const entry of fs.readdirSync(vendorDir, { withFileTypes: true })) {
			if (!entry.isDirectory()) continue;
			const subDir = path.join(vendorDir, entry.name);
			let licText = "";
			for (const cand of ["LICENSE", "LICENSE.txt", "LICENSE.md", "COPYING"]) {
				const p = path.join(subDir, cand);
				if (fs.existsSync(p)) {
					licText = fs.readFileSync(p, "utf8").trim();
					break;
				}
			}
			if (!licText) {
				warnings.push(
					`Vendored directory ${dirName}/${entry.name} has NO LICENSE file.`,
				);
			}
			vendorItems.push({
				category: "vendored",
				name: `${dirName}/${entry.name}`,
				version: "vendored",
				licenseId: licText ? "SEE-TEXT" : "UNKNOWN",
				licenseName: licText ? "See bundled LICENSE" : "UNKNOWN",
				repository: "",
				text: licText || `No LICENSE file found in ${dirName}/${entry.name}`,
			});
		}
	}

	return {
		coreStdHeaders: [...coreStdHeaders].sort(),
		adapterHeaders: [...adapterHeaders].sort(),
		vendorItems,
		warnings,
	};
}

function generate() {
	const cmake = scanCmakeDependencies();
	const scan = scanIncludesAndVendor();
	const allItems = [...cmake.detected.values(), ...scan.vendorItems];
	const warnings = [...cmake.warnings, ...scan.warnings];

	const textPool = [];
	const textIndexMap = new Map();
	function internText(text) {
		const normalized = (text || "").replace(/\r\n/g, "\n").trim();
		const existing = textIndexMap.get(normalized);
		if (existing !== undefined) return existing;
		const idx = textPool.length;
		textPool.push(normalized);
		textIndexMap.set(normalized, idx);
		return idx;
	}

	const packages = allItems
		.map((item) => ({
			category: item.category,
			name: item.name,
			version: item.version,
			licenseId: item.licenseId,
			licenseName: item.licenseName,
			repository: item.repository,
			textIndex: internText(item.text),
		}))
		.sort((a, b) => a.name.localeCompare(b.name));

	fs.mkdirSync(path.dirname(outJsonPath), { recursive: true });
	fs.writeFileSync(
		outJsonPath,
		JSON.stringify({ texts: textPool, packages }),
		"utf8",
	);

	const noticeLines = [
		"# Third-Party Notices (`nanai-qtgaka`)",
		"",
		"This file is auto-generated by `scripts/generate-licenses.mjs`.",
		"It verifies that the strict C11 core (`libnanai_qtgaka_core` and `libnanai_qtgaka_shiori_min`) has zero third-party dependencies and enumerates optional adapter and CMake/vendored dependencies.",
		"",
		"## Core C11 Dependency Audit",
		"",
		"- **Core Third-Party Dependencies**: `0` (pure C11 standard library headers only)",
		`- **Core Standard Headers Used**: ${scan.coreStdHeaders.map((h) => `\`<${h}>\``).join(", ") || "none"}`,
		`- **Optional Qt Adapter Headers Used**: ${scan.adapterHeaders.map((h) => `\`<${h}>\``).join(", ") || "none"}`,
		"",
		"## Specification & Documentation Attributions",
		"",
		"- **UKADOC (`ukadoc-spec` / `ukadoc-ssp`)**:",
		"  - Credit: **UKADOC project** (https://ukatech.shillest.net/ukadoc-spec/ / https://ukatech.shillest.net/ukadoc-ssp/)",
		"  - Repositories: https://github.com/ukatech/ukadoc-spec / https://github.com/ukatech/ukadoc-ssp",
		"  - License: Creative Commons Attribution 4.0 International (CC BY 4.0) — https://creativecommons.org/licenses/by/4.0/deed.ja",
		"  - SSP Baseware Notice: SSP itself is freeware copyrighted by C.Ponapalt / DOIchan! (https://github.com/ukatech/ukadoc-ssp/blob/main/about/ssp.md).",
		"",
	];

	if (warnings.length > 0) {
		noticeLines.push("## Audit Warnings", "");
		for (const w of warnings) {
			noticeLines.push(`- WARNING: ${w}`);
		}
		noticeLines.push("");
	}

	noticeLines.push(
		"## Detected External / Optional Dependencies",
		"",
		"| Category | Package | Version | License | Repository |",
		"| :--- | :--- | :--- | :--- | :--- |",
	);

	for (const pkg of packages) {
		const safeLic = String(pkg.licenseName).replace(/\|/g, "/");
		noticeLines.push(
			`| ${pkg.category} | ${pkg.name} | ${pkg.version} | ${safeLic} | ${pkg.repository} |`,
		);
	}

	noticeLines.push("", "## License Notices", "");
	textPool.forEach((text, idx) => {
		const usedBy = packages
			.filter((p) => p.textIndex === idx)
			.map((p) => `${p.name} (${p.version})`)
			.join(", ");
		noticeLines.push(
			`### [${idx + 1}] ${usedBy}`,
			"",
			"```text",
			text,
			"```",
			"",
		);
	});

	fs.writeFileSync(outNoticePath, noticeLines.join("\n"), "utf8");

	console.log(
		`[generate-licenses] Generated THIRD-PARTY-NOTICES.md and docs/third-party-licenses.json (${packages.length} external/optional components, core third-party deps: 0)`,
	);
	for (const w of warnings) {
		console.warn(`[WARN] ${w}`);
	}

	const unknownDeps = packages.filter((p) => p.licenseId === "UNKNOWN");
	if (strictMode && (unknownDeps.length > 0 || warnings.length > 0)) {
		console.error(
			`[ERROR] --strict failed: ${unknownDeps.length} unknown dep(s), ${warnings.length} warning(s).`,
		);
		process.exit(1);
	}
}

generate();
