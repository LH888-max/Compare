#include "structuredsemantic.h"

#include <QCoreApplication>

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

    if (g_failures > 0) {
        std::cerr << "test_structured_diff finished with " << g_failures << " failure(s)." << std::endl;
        return 1;
    }
    return 0;
}
