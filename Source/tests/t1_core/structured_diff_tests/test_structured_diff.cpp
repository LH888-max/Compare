#include "structuredsemantic.h"
#include "structured_merge.h"

#include <QCoreApplication>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>

#include <iostream>

namespace {

int g_failures = 0;

bool require(bool condition, const char* message)
{
    if (!condition) {
        ++g_failures;
        std::cerr << "FAILED: " << message << std::endl;
    }
    return condition;
}

} // namespace

int main(int argc, char* argv[])
{
    QCoreApplication app(argc, argv);

    // 1. JSON semantic equivalence (key order & whitespace), diff, merge, and patch
    {
        const QString leftJson = QString::fromUtf8(
            "{\n  \"b\": 2,\n  \"a\": \"你好\",\n  \"items\": [1, 2, 3]\n}\n");
        const QString reorderedJson = QString::fromUtf8(
            "{\"a\":\"你好\",\"b\":2,\"items\":[1,2,3]}");
        semantic::Document dLeft, dSame;
        require(semantic::parseDocument(leftJson, textcompare::StructuredFormat::Json, &dLeft)
                    && semantic::parseDocument(reorderedJson, textcompare::StructuredFormat::Json, &dSame),
                "parse reordered JSON documents");
        const semantic::DiffResult eqRes = semantic::diffDocuments(dLeft, dSame);
        require(eqRes.ok && eqRes.totalLeafDiffs == 0,
                "reordered JSON with identical semantics must report 0 diffs");

        const QString rightJson = QString::fromUtf8(
            "{\n  \"a\": \"世界\",\n  \"b\": 2,\n  \"c\": true,\n  \"items\": [1, 9]\n}\n");
        semantic::Document dRight;
        require(semantic::parseDocument(rightJson, textcompare::StructuredFormat::Json, &dRight),
                "parse modified JSON");
        const semantic::DiffResult diffRes = semantic::diffDocuments(dLeft, dRight);
        require(diffRes.ok && diffRes.totalLeafDiffs >= 3
                    && diffRes.modifiedCount >= 1 && diffRes.rightOnlyCount >= 1,
                "JSON diff must report modified/added/removed leaves");

        QVector<QVector<semantic::PathStep>> paths;
        semantic::collectDiffPaths(diffRes.root, &paths);
        require(!paths.isEmpty(), "collectDiffPaths must return changed node paths");

        QVector<QVector<semantic::PathStep>> sorted;
        semantic::sortMergeStepsSafe(paths, dLeft, dRight, &sorted);
        require(sorted.size() == paths.size(), "sortMergeStepsSafe must preserve count");

        // Merge single modified key "a" from right -> left
        semantic::Document merged = dLeft;
        QVector<semantic::PathStep> stepA;
        semantic::PathStep k;
        k.kind = semantic::PathStep::Key;
        k.name = QStringLiteral("a");
        stepA.append(k);
        QString err;
        require(semantic::applySubtreeMerge(&merged, dRight, stepA, &err),
                "applySubtreeMerge on JSON key 'a' should succeed");
        const semantic::Node* nodeA = semantic::findNodeBySteps(merged, stepA);
        require(nodeA && nodeA->textVal == QString::fromUtf8("世界"),
                "merged JSON node 'a' must hold right value");

        QString patched;
        bool usedFallback = false;
        require(semantic::patchDocumentText(leftJson, dLeft, merged, &patched, &usedFallback, &err)
                    && patched.contains(QString::fromUtf8("世界")),
                "patchDocumentText should update JSON key cleanly");

        QString canonLeft, canonSame, warn;
        require(semantic::canonicalizeText(leftJson, textcompare::StructuredFormat::Json, &canonLeft, &warn)
                    && semantic::canonicalizeText(reorderedJson, textcompare::StructuredFormat::Json, &canonSame, &warn)
                    && canonLeft == canonSame,
                "canonicalizeText must produce identical output for semantically equal JSON");
    }

    // 2. YAML multi-document split/replace/join preserving untouched doc & comments
    {
        const QString yaml = QString::fromUtf8(
            "# header comment\n"
            "kind: Service\n"
            "metadata:\n"
            "  name: svc-a\n"
            "---\n"
            "kind: ConfigMap\n"
            "data:\n"
            "  mode: prod # inline comment\n");
        QVector<semantic::YamlDocSlice> slices;
        require(semantic::splitYamlDocuments(yaml, &slices) && slices.size() == 2,
                "splitYamlDocuments must detect 2 YAML documents");
        const QString replaced = semantic::replaceYamlDocumentSlice(
            slices, 0, QString::fromUtf8("# header comment\nkind: Service\nmetadata:\n  name: svc-b\n"));
        require(replaced.contains(QStringLiteral("svc-b"))
                    && replaced.contains(QStringLiteral("mode: prod # inline comment")),
                "replaceYamlDocumentSlice must keep untouched doc and inline comment");

        // v8.0.0 Batch 2: native multi-doc YAML parseDocument, canonicalizeText, diffDocuments, and lossless patchDocumentText
        semantic::Document multiDocL, multiDocR;
        const QString yamlR = QString::fromUtf8(
            "# header comment\n"
            "kind: Service\n"
            "metadata:\n"
            "  name: svc-b\n"
            "---\n"
            "kind: ConfigMap\n"
            "data:\n"
            "  mode: prod # inline comment\n");
        require(semantic::parseDocument(yaml, textcompare::StructuredFormat::Yaml, &multiDocL)
                    && multiDocL.ok && multiDocL.isMultiDocYaml && multiDocL.root.children.size() == 2
                    && semantic::parseDocument(yamlR, textcompare::StructuredFormat::Yaml, &multiDocR)
                    && multiDocR.ok && multiDocR.isMultiDocYaml,
                "parseDocument must natively parse multi-doc YAML streams");
        const semantic::DiffResult multiDiff = semantic::diffDocuments(multiDocL, multiDocR);
        require(multiDiff.ok && multiDiff.totalLeafDiffs == 1 && multiDiff.modifiedCount == 1,
                "multi-doc YAML diff must report exact 1 leaf diff across documents");
        QString patchedMulti, canonMulti, warnMulti;
        bool multiFb = false;
        require(semantic::patchDocumentText(yaml, multiDocL, multiDocR, &patchedMulti, &multiFb, &warnMulti)
                    && !multiFb
                    && patchedMulti.contains(QStringLiteral("svc-b"))
                    && patchedMulti.contains(QStringLiteral("# header comment"))
                    && patchedMulti.contains(QStringLiteral("mode: prod # inline comment")),
                "patchDocumentText on multi-doc YAML must preserve untouched doc comments and headers");
        require(semantic::canonicalizeText(yaml, textcompare::StructuredFormat::Yaml, &canonMulti, &warnMulti)
                    && canonMulti.contains(QStringLiteral("---\n")),
                "canonicalizeText must support multi-doc YAML round-trip");
    }

    // 3. XML attribute diff, comment ignore toggle, and merge
    {
        const QString xmlL = QString::fromUtf8(
            "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
            "<root><!-- note L --><item id=\"1\" value=\"old\"/></root>\n");
        const QString xmlR = QString::fromUtf8(
            "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
            "<root><!-- note R --><item id=\"1\" value=\"new\"/></root>\n");
        semantic::Document dL, dR;
        require(semantic::parseDocument(xmlL, textcompare::StructuredFormat::Xml, &dL)
                    && semantic::parseDocument(xmlR, textcompare::StructuredFormat::Xml, &dR),
                "parse XML documents");
        semantic::DiffOptions ignoreComments;
        ignoreComments.ignoreXmlComments = true;
        const semantic::DiffResult r1 = semantic::diffDocuments(dL, dR, ignoreComments);
        semantic::DiffOptions keepComments;
        keepComments.ignoreXmlComments = false;
        const semantic::DiffResult r2 = semantic::diffDocuments(dL, dR, keepComments);
        require(r1.ok && r1.totalLeafDiffs == 1,
                "XML diff ignoring comments should report only @value diff");
        require(r2.ok && r2.totalLeafDiffs >= 2,
                "XML diff keeping comments should report comment diff as well");
    }

    // 4. INI case-insensitive keys & TOML comment-preserving parse/diff
    {
        const QString iniL = QStringLiteral("[App]\nPort=8080\nName=Demo\n");
        const QString iniR = QStringLiteral("[app]\nport=8080\nname=Demo\n");
        semantic::Document dL, dR;
        require(semantic::parseDocument(iniL, textcompare::StructuredFormat::Ini, &dL)
                    && semantic::parseDocument(iniR, textcompare::StructuredFormat::Ini, &dR),
                "parse INI documents");
        const semantic::DiffResult eqIni = semantic::diffDocuments(dL, dR);
        require(eqIni.ok && eqIni.totalLeafDiffs == 0,
                "INI diff must treat section/key names case-insensitively");

        const QString tomlL = QStringLiteral("# service\n[server]\nhost = \"localhost\"\nport = 8080\n");
        const QString tomlR = QStringLiteral("# service\n[server]\nhost = \"0.0.0.0\"\nport = 8080\n");
        semantic::Document tL, tR;
        require(semantic::parseDocument(tomlL, textcompare::StructuredFormat::Toml, &tL)
                    && semantic::parseDocument(tomlR, textcompare::StructuredFormat::Toml, &tR),
                "parse TOML documents");
        const semantic::DiffResult tDiff = semantic::diffDocuments(tL, tR);
        require(tDiff.ok && tDiff.totalLeafDiffs == 1 && tDiff.modifiedCount == 1,
                "TOML diff should detect exact single host modification");
    }

    // 5. Malformed & boundary inputs fail gracefully
    {
        semantic::Document badJson, badXml, emptyDoc;
        require(!semantic::parseDocument(QStringLiteral("{unclosed"), textcompare::StructuredFormat::Json, &badJson)
                    && !badJson.error.isEmpty(),
                "unclosed JSON must fail with non-empty error");
        require(!semantic::parseDocument(QStringLiteral("<root><a/></other>"), textcompare::StructuredFormat::Xml, &badXml)
                    && !badXml.error.isEmpty(),
                "mismatched XML must fail with non-empty error");
        require(!semantic::parseDocument(QString(), textcompare::StructuredFormat::Json, &emptyDoc),
                "empty JSON must fail cleanly");

        // Excess nesting depth must be rejected (no stack overflow)
        const QString deepJson = QString(200, QLatin1Char('[')) + QString(200, QLatin1Char(']'));
        semantic::Document deepDoc;
        require(!semantic::parseDocument(deepJson, textcompare::StructuredFormat::Json, &deepDoc),
                "excessive JSON nesting depth (>128) must be rejected");
    }

    // 6. v7.7.1 P1-1B: yyjson JSONC/64-bit int, toml++ dates/array-of-tables/malformed, ryml anchors/merge/malformed
    {
        // JSONC comments + trailing comma + exact 64-bit integer preservation
        const QString jsonc = QStringLiteral(
            "{\n"
            "  // line comment\n"
            "  \"bigId\": 9007199254740993,\n"
            "  /* block comment */\n"
            "  \"arr\": [1, 2, ],\n"
            "}\n");
        semantic::Document jcDoc;
        require(semantic::parseDocument(jsonc, textcompare::StructuredFormat::Json, &jcDoc)
                    && jcDoc.ok && jcDoc.root.entries.size() == 2
                    && jcDoc.root.entries.at(0).second.textVal == QStringLiteral("9007199254740993"),
                "yyjson adapter must support JSONC comments, trailing commas, and exact >53-bit integers");

        // TOML dates, array of tables, multiline literal, and malformed rejection
        const QString richToml = QStringLiteral(
            "created = 2026-12-25T08:00:00Z\n"
            "[[products]]\n"
            "name = \"Hammer\"\n"
            "sku = 738594937\n"
            "[[products]]\n"
            "name = \"Nail\"\n");
        semantic::Document rtDoc, badToml;
        require(semantic::parseDocument(richToml, textcompare::StructuredFormat::Toml, &rtDoc)
                    && rtDoc.ok && rtDoc.root.entries.size() == 2,
                "toml++ adapter must parse ISO dates and [[array-of-tables]]");
        require(!semantic::parseDocument(QStringLiteral("[broken\nkey = = 1"), textcompare::StructuredFormat::Toml, &badToml)
                    && !badToml.error.isEmpty(),
                "toml++ adapter must reject malformed TOML with error");

        // YAML anchors, merge keys, and malformed syntax / anchor-bomb safety (no abort!)
        const QString anchorYaml = QStringLiteral(
            "defaults: &def\n"
            "  timeout: 30\n"
            "  retries: 3\n"
            "service:\n"
            "  <<: *def\n"
            "  timeout: 60\n");
        semantic::Document ayDoc, badYaml;
        require(semantic::parseDocument(anchorYaml, textcompare::StructuredFormat::Yaml, &ayDoc)
                    && ayDoc.ok && ayDoc.root.kind == semantic::Node::Object,
                "ryml adapter must parse YAML anchors and merge keys cleanly");
        require(!semantic::parseDocument(QStringLiteral("a: [1, 2\nb: : : {{{"), textcompare::StructuredFormat::Yaml, &badYaml)
                    && !badYaml.error.isEmpty(),
                "ryml adapter must convert parse errors into clean failure without aborting");

        // Adversarial regressions: deep nested YAML (>2000 levels) and cyclic aliases must never stack-overflow
        semantic::Document deepYamlDoc, cyclicYamlDoc;
        const QString deepYaml = QString(2000, QLatin1Char('[')) + QString(2000, QLatin1Char(']'));
        require(!semantic::parseDocument(deepYaml, textcompare::StructuredFormat::Yaml, &deepYamlDoc)
                    && !deepYamlDoc.error.isEmpty(),
                "deeply nested YAML (>2000 levels) must fail cleanly without stack overflow");
        require(!semantic::parseDocument(QStringLiteral("a: &x\n  - *x\n"), textcompare::StructuredFormat::Yaml, &cyclicYamlDoc)
                    && !cyclicYamlDoc.error.isEmpty(),
                "cyclic YAML alias (a: &x [*x]) must be rejected cleanly without stack overflow");
    }

    // 7. v7.7.1: Official malformed suites direct parser stress (JSONTestSuite + toml-test + yaml-test-suite)
    {
        QDir probeDir(QCoreApplication::applicationDirPath());
        QString suitesRoot;
        for (int depth = 0; depth < 6; ++depth) {
            const QString candidate = probeDir.filePath(QStringLiteral("_real_samples/00_malformed_edge/official_suites"));
            if (QFileInfo::exists(candidate)) {
                suitesRoot = candidate;
                break;
            }
            if (!probeDir.cdUp()) break;
        }
        if (!suitesRoot.isEmpty()) {
            const auto readBoundedText = [](const QString& path, QString* out) {
                QFile f(path);
                if (!f.open(QIODevice::ReadOnly)) return false;
                const QByteArray raw = f.read(semantic::kMaxSemanticInputChars + 1);
                *out = QString::fromUtf8(raw);
                return true;
            };

            const QString jsonDir = suitesRoot + QStringLiteral("/json_test_suite");
            if (QFileInfo::exists(jsonDir)) {
                int totalJson = 0, yOk = 0, nRejected = 0, rejectedWithoutMsg = 0;
                bool deepArrayRejected = false;
                QDirIterator it(jsonDir, {QStringLiteral("*.json")}, QDir::Files, QDirIterator::Subdirectories);
                while (it.hasNext()) {
                    const QString path = it.next();
                    const QString name = QFileInfo(path).fileName();
                    QString content;
                    if (!readBoundedText(path, &content)) continue;
                    ++totalJson;
                    semantic::Document doc;
                    const bool ok = semantic::parseDocument(content, textcompare::StructuredFormat::Json, &doc);
                    if (name.startsWith(QLatin1String("y_")) && ok) ++yOk;
                    if (name.startsWith(QLatin1String("n_")) && !ok) {
                        ++nRejected;
                        if (doc.error.isEmpty()) ++rejectedWithoutMsg;
                    }
                    if (name == QLatin1String("n_structure_100000_opening_arrays.json")) {
                        deepArrayRejected = (!ok && !doc.error.isEmpty());
                    }
                }
                require(totalJson >= 300 && yOk >= 80 && nRejected >= 150
                            && rejectedWithoutMsg == 0 && deepArrayRejected,
                        "official JSONTestSuite must actually exercise yyjson and reject invalid/deep JSON cleanly");
            }

            const QString tomlDir = suitesRoot + QStringLiteral("/toml_test");
            if (QFileInfo::exists(tomlDir)) {
                int totalToml = 0, validOk = 0, invalidRejected = 0, rejectedWithoutMsg = 0;
                QDirIterator it(tomlDir, {QStringLiteral("*.toml")}, QDir::Files, QDirIterator::Subdirectories);
                while (it.hasNext()) {
                    const QString path = it.next();
                    const QString normPath = QDir::fromNativeSeparators(path);
                    QString content;
                    if (!readBoundedText(path, &content)) continue;
                    ++totalToml;
                    semantic::Document doc;
                    const bool ok = semantic::parseDocument(content, textcompare::StructuredFormat::Toml, &doc);
                    if (normPath.contains(QLatin1String("/invalid/"))) {
                        if (!ok) {
                            ++invalidRejected;
                            if (doc.error.isEmpty()) ++rejectedWithoutMsg;
                        }
                    } else if (ok) {
                        ++validOk;
                    }
                }
                require(totalToml >= 700 && validOk >= 100 && invalidRejected >= 400
                            && rejectedWithoutMsg == 0,
                        "official toml-test suite must actually exercise toml++ and reject invalid TOML cleanly");
            }

            const QString yamlDir = suitesRoot + QStringLiteral("/yaml_test_suite");
            if (QFileInfo::exists(yamlDir)) {
                auto unescapeYamlSuiteText = [](QString s) {
                    // Standard yaml-test-suite visual markers: ␣(space), —»/»(tab), ↵(LF), ←(CR), ∎(no final LF), ⇔(BOM)
                    s.replace(QString::fromUtf8("———»"), QStringLiteral("\t"));
                    s.replace(QString::fromUtf8("——»"), QStringLiteral("\t"));
                    s.replace(QString::fromUtf8("—»"), QStringLiteral("\t"));
                    s.replace(QString::fromUtf8("»"), QStringLiteral("\t"));
                    s.replace(QString::fromUtf8("␣"), QStringLiteral(" "));
                    s.replace(QString::fromUtf8("↵"), QStringLiteral("\n"));
                    s.replace(QString::fromUtf8("←"), QStringLiteral("\r"));
                    s.replace(QString::fromUtf8("⇔"), QString::fromUtf8("\xEF\xBB\xBF"));
                    if (s.endsWith(QString::fromUtf8("∎\n"))) {
                        s.chop(2);
                    } else if (s.endsWith(QString::fromUtf8("∎"))) {
                        s.chop(1);
                    }
                    return s;
                };
                int totalYaml = 0, payloadCount = 0, failCases = 0, failRejected = 0, validOk = 0, rejectedWithoutMsg = 0;
                QDirIterator it(yamlDir, {QStringLiteral("*.yaml")}, QDir::Files, QDirIterator::Subdirectories);
                while (it.hasNext()) {
                    const QString path = it.next();
                    QString content;
                    if (!readBoundedText(path, &content)) continue;
                    ++totalYaml;
                    semantic::Document specDoc;
                    if (!semantic::parseDocument(content, textcompare::StructuredFormat::Yaml, &specDoc)) {
                        if (specDoc.error.isEmpty()) ++rejectedWithoutMsg;
                        continue;
                    }
                    if (specDoc.root.kind != semantic::Node::Array) continue;
                    for (const semantic::Node& item : specDoc.root.children) {
                        if (item.kind != semantic::Node::Object) continue;
                        bool hasYaml = false;
                        bool isFail = false;
                        QString payload;
                        for (const auto& kv : item.entries) {
                            if (kv.first == QLatin1String("yaml") && kv.second.kind == semantic::Node::String) {
                                hasYaml = true;
                                payload = unescapeYamlSuiteText(kv.second.textVal);
                            } else if (kv.first == QLatin1String("fail") && kv.second.kind == semantic::Node::Bool) {
                                isFail = kv.second.boolVal;
                            }
                        }
                        if (!hasYaml) continue;
                        ++payloadCount;
                        if (isFail) ++failCases;
                        semantic::Document payloadDoc;
                        const bool ok = semantic::parseDocument(payload, textcompare::StructuredFormat::Yaml, &payloadDoc);
                        if (ok) {
                            if (!isFail) ++validOk;
                        } else {
                            if (payloadDoc.error.isEmpty()) ++rejectedWithoutMsg;
                            if (isFail) ++failRejected;
                        }
                    }
                }
                require(totalYaml >= 300 && payloadCount >= 300 && failCases >= 50
                            && failRejected >= 35 && validOk >= 150 && rejectedWithoutMsg == 0,
                        "official yaml-test-suite must actually exercise ryml on embedded valid & fail payloads without crashing");
            }
        }
    }

    // 8. v8.0.0 Batch 2: Tree-level 3-Way Structured Semantic Merge (JSON/YAML multi-doc/XML/TOML + smart arrays)
    {
        // 8a. JSON: key-order independent auto-merge + comment-preserving JSONC patch + conflict resolution
        const QString jBase = QStringLiteral(
            "{\n"
            "  // service config\n"
            "  \"host\": \"127.0.0.1\",\n"
            "  \"port\": 8080,\n"
            "  \"retries\": 3,\n"
            "  \"nested\": { \"a\": 1, \"b\": 2 }\n"
            "}\n");
        const QString jLeft = QStringLiteral(
            "{\n"
            "  // service config\n"
            "  \"nested\": { \"b\": 2, \"a\": 10 },\n"
            "  \"retries\": 3,\n"
            "  \"port\": 8080,\n"
            "  \"host\": \"0.0.0.0\"\n"
            "}\n");
        const QString jRight = QStringLiteral(
            "{\"port\":9090,\"host\":\"127.0.0.1\",\"retries\":3,\"nested\":{\"a\":1,\"b\":20}}\n");
        semantic::StructuredMergeOptions jOpts;
        jOpts.format = textcompare::StructuredFormat::Json;
        const semantic::StructuredMergeResult jRes = semantic::mergeDocumentsThreeWay(jBase, jLeft, jRight, jOpts);
        semantic::Document jVerify;
        require(jRes.ok && jRes.clean && jRes.conflictCount == 0
                    && jRes.autoLeftCount == 2 && jRes.autoRightCount == 2
                    && !jRes.usedFallbackSerializer
                    && jRes.mergedText.contains(QStringLiteral("// service config"))
                    && semantic::parseDocument(jRes.mergedText, textcompare::StructuredFormat::Json, &jVerify)
                    && jVerify.ok,
                "JSON 3-way semantic merge must ignore key order & whitespace, auto-merge cleanly, and preserve comments");

        // 8b. JSON conflict + node-level choice resolution + keyed object array smart matching
        const QString aBase = QStringLiteral(
            "{\"title\":\"base\",\"users\":[{\"id\":1,\"role\":\"user\"},{\"id\":2,\"role\":\"viewer\"}],\"tags\":[\"a\",\"b\",\"c\"]}");
        const QString aLeft = QStringLiteral(
            "{\"title\":\"left-title\",\"users\":[{\"id\":0,\"role\":\"bot\"},{\"id\":1,\"role\":\"admin\"},{\"id\":2,\"role\":\"viewer\"}],\"tags\":[\"A\",\"b\",\"c\"]}");
        const QString aRight = QStringLiteral(
            "{\"title\":\"right-title\",\"users\":[{\"id\":1,\"role\":\"user\"},{\"id\":2,\"role\":\"editor\"}],\"tags\":[\"a\",\"b\",\"c\",\"d\"]}");
        semantic::StructuredMergeResult aRes = semantic::mergeDocumentsThreeWay(aBase, aLeft, aRight, jOpts);
        require(aRes.ok && !aRes.clean && aRes.conflictCount == 1,
                "keyed object array insertion + remote field edit + LCS scalar array edit must leave only 1 true conflict on $.title");
        QVector<QString> cPaths;
        semantic::collectMergeConflictPaths(aRes.root, &cPaths);
        require(cPaths.size() == 1 && cPaths.first() == QStringLiteral("$.title"),
                "only $.title must be reported as a conflict");
        QString cErr;
        require(semantic::setMergeNodeChoice(&aRes, QStringLiteral("$.title"), semantic::MergeChoice::Right, &cErr)
                    && aRes.clean && aRes.conflictCount == 0
                    && aRes.mergedText.contains(QStringLiteral("\"right-title\""))
                    && aRes.mergedText.contains(QStringLiteral("\"bot\""))
                    && aRes.mergedText.contains(QStringLiteral("\"admin\""))
                    && aRes.mergedText.contains(QStringLiteral("\"editor\""))
                    && aRes.mergedText.contains(QStringLiteral("\"A\""))
                    && aRes.mergedText.contains(QStringLiteral("\"d\"")),
                "resolving $.title to Right must preserve smart keyed array and LCS array auto-merges cleanly");

        // 8c. Multi-document YAML 3-way merge with reordered docs and comment preservation
        const QString yBase = QStringLiteral(
            "# svc header\n"
            "kind: Service\n"
            "metadata:\n"
            "  name: api\n"
            "spec:\n"
            "  port: 80\n"
            "---\n"
            "# cm header\n"
            "kind: ConfigMap\n"
            "metadata:\n"
            "  name: cfg\n"
            "data:\n"
            "  env: staging\n");
        const QString yLeft = QStringLiteral(
            "# cm header\n"
            "kind: ConfigMap\n"
            "metadata:\n"
            "  name: cfg\n"
            "data:\n"
            "  env: staging\n"
            "---\n"
            "# svc header\n"
            "kind: Service\n"
            "metadata:\n"
            "  name: api\n"
            "spec:\n"
            "  port: 443\n");
        const QString yRight = QStringLiteral(
            "# svc header\n"
            "kind: Service\n"
            "metadata:\n"
            "  name: api\n"
            "spec:\n"
            "  port: 80\n"
            "---\n"
            "# cm header\n"
            "kind: ConfigMap\n"
            "metadata:\n"
            "  name: cfg\n"
            "data:\n"
            "  env: prod\n");
        semantic::StructuredMergeOptions yOpts;
        yOpts.format = textcompare::StructuredFormat::Yaml;
        const semantic::StructuredMergeResult yRes = semantic::mergeDocumentsThreeWay(yBase, yLeft, yRight, yOpts);
        semantic::Document yVerify;
        require(yRes.ok && yRes.clean && yRes.conflictCount == 0
                    && yRes.mergedText.contains(QStringLiteral("443"))
                    && yRes.mergedText.contains(QStringLiteral("prod"))
                    && yRes.mergedText.contains(QStringLiteral("# svc header"))
                    && yRes.mergedText.contains(QStringLiteral("# cm header"))
                    && semantic::parseDocument(yRes.mergedText, textcompare::StructuredFormat::Yaml, &yVerify)
                    && yVerify.ok && yVerify.isMultiDocYaml && yVerify.root.children.size() == 2,
                "multi-doc YAML 3-way merge must match documents by kind/name even when reordered and keep comments");

        // 8d. XML 3-way merge: attribute order independent + keyed element matching
        const QString xBase = QStringLiteral(
            "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
            "<cfg><item id=\"1\" a=\"1\" b=\"2\"/><item id=\"2\" a=\"3\" b=\"4\"/></cfg>\n");
        const QString xLeft = QStringLiteral(
            "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
            "<cfg><item b=\"2\" id=\"1\" a=\"10\"/><item id=\"2\" a=\"3\" b=\"4\"/></cfg>\n");
        const QString xRight = QStringLiteral(
            "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
            "<cfg><item id=\"2\" b=\"40\" a=\"3\"/><item id=\"1\" a=\"1\" b=\"2\"/></cfg>\n");
        semantic::StructuredMergeOptions xOpts;
        xOpts.format = textcompare::StructuredFormat::Xml;
        const semantic::StructuredMergeResult xRes = semantic::mergeDocumentsThreeWay(xBase, xLeft, xRight, xOpts);
        semantic::Document xVerify;
        require(xRes.ok && xRes.clean && xRes.conflictCount == 0
                    && xRes.mergedText.contains(QStringLiteral("a=\"10\""))
                    && xRes.mergedText.contains(QStringLiteral("b=\"40\""))
                    && semantic::parseDocument(xRes.mergedText, textcompare::StructuredFormat::Xml, &xVerify)
                    && xVerify.ok,
                "XML 3-way merge must match elements by @id and ignore attribute/element order");

        // 8e. TOML 3-way merge with comments preserved
        const QString tBase = QStringLiteral("# app toml\n[server]\nhost = \"127.0.0.1\"\nport = 8080\n");
        const QString tLeft = QStringLiteral("# app toml\n[server]\nhost = \"0.0.0.0\"\nport = 8080\n");
        const QString tRight = QStringLiteral("# app toml\n[server]\nport = 9090\nhost = \"127.0.0.1\"\n");
        semantic::StructuredMergeOptions tOpts;
        tOpts.format = textcompare::StructuredFormat::Toml;
        const semantic::StructuredMergeResult tRes = semantic::mergeDocumentsThreeWay(tBase, tLeft, tRight, tOpts);
        semantic::Document tVerify;
        require(tRes.ok && tRes.clean && tRes.conflictCount == 0
                    && !tRes.usedFallbackSerializer
                    && tRes.mergedText.contains(QStringLiteral("# app toml"))
                    && tRes.mergedText.contains(QStringLiteral("0.0.0.0"))
                    && tRes.mergedText.contains(QStringLiteral("9090"))
                    && semantic::parseDocument(tRes.mergedText, textcompare::StructuredFormat::Toml, &tVerify)
                    && tVerify.ok,
                "TOML 3-way merge must auto-merge independent keys while preserving comments");

        // 8f. Modify vs Delete conflict + malformed input safety
        const QString mdResBase = QStringLiteral("{\"k\":1,\"keep\":true}");
        const QString mdResLeft = QStringLiteral("{\"keep\":true}");
        const QString mdResRight = QStringLiteral("{\"k\":2,\"keep\":true}");
        const semantic::StructuredMergeResult mdRes = semantic::mergeDocumentsThreeWay(mdResBase, mdResLeft, mdResRight, jOpts);
        require(mdRes.ok && !mdRes.clean && mdRes.conflictCount == 1,
                "delete-vs-modify on same key must produce a conflict");
        const semantic::StructuredMergeResult badRes = semantic::mergeDocumentsThreeWay(jBase, QStringLiteral("{bad"), jRight, jOpts);
        require(!badRes.ok && !badRes.error.isEmpty(),
                "malformed structured merge input must fail cleanly with error message");
    }

    if (g_failures > 0) {
        std::cerr << "test_structured_diff finished with " << g_failures << " failure(s)." << std::endl;
        return 1;
    }
    return 0;
}
