#include "htmlreport2.h"
#include "i18n.h"

#include <QJsonDocument>
#include <QJsonObject>

#include <QTextStream>

namespace htmlreport2 {

QString escape(const QString& value)
{
    QString out;
    out.reserve(value.size() + 16);
    for (QChar ch : value) {
        switch (ch.unicode()) {
        case '&': out += QLatin1String("&amp;"); break;
        case '<': out += QLatin1String("&lt;"); break;
        case '>': out += QLatin1String("&gt;"); break;
        case '"': out += QLatin1String("&quot;"); break;
        case '\'': out += QLatin1String("&#39;"); break;
        default: out += ch; break;
        }
    }
    return out;
}

QString themeCssVariables()
{
    return QStringLiteral(R"CSS(:root{
  --bg:#F5F5F7;--surface:#FFFFFF;--surface-alt:#F5F5F7;--alt:#F5F5F7;--border:rgba(0,0,0,0.08);--border-strong:rgba(0,0,0,0.16);
  --text:#1D1D1F;--text-sub:#6E6E73;--sub:#6E6E73;--text-muted:#6E6E73;--accent:#007AFF;--accent-soft:#E5F1FF;--accent-fg:#0066D6;--accent-fill:#0066D6;
  --mod-bg:#FFF5E6;--mod-fg:#9A5200;--mod-mark:#FF9500;
  --left-bg:#FFF0EF;--left-fg:#A80010;--left-mark:#FF3B30;
  --right-bg:#EAF9EE;--right-fg:#156B2F;--right-mark:#34C759;
  --minor-bg:#EDF5FF;--minor-fg:#0052AD;--minor-mark:#007AFF;
  --eq-bg:#EAF9EE;--eq-fg:#156B2F;--eq-row-bg:#FFFFFF;--eq-row-fg:#1D1D1F;--eq-badge:#EAF9EE;--eq-badge-fg:#156B2F;
  --diff-bg:#FFF0EF;--diff-fg:#A80010;
  --warn-bg:#FFF5E6;--warn-fg:#9A5200;--warn-mark:#FF9500;
  --err-bg:#FFF5E6;--err-fg:#9A5200;--err-mark:#FF9500;
  --hdr-bg:#FFF9E6;--hdr-fg:#7A5700;--hdr-mark:#FF9500;
  --shadow:0 1px 3px rgba(0,0,0,0.06);--jump-ring:#007AFF;
}
html[data-theme="dark"]{
  --bg:#1C1C1E;--surface:#262629;--surface-alt:#2E2E32;--alt:#2E2E32;--border:rgba(255,255,255,0.09);--border-strong:rgba(255,255,255,0.16);
  --text:#F5F5F7;--text-sub:#A1A1A6;--sub:#A1A1A6;--text-muted:#A1A1A6;--accent:#0A84FF;--accent-soft:#1B324D;--accent-fg:#64B5FF;--accent-fill:#0A84FF;
  --mod-bg:#3A2B18;--mod-fg:#FFB340;--mod-mark:#FF9F0A;
  --left-bg:#3D201E;--left-fg:#FF6961;--left-mark:#FF453A;
  --right-bg:#1D3523;--right-fg:#4BD96E;--right-mark:#30D158;
  --minor-bg:#1B324D;--minor-fg:#64B5FF;--minor-mark:#0A84FF;
  --eq-bg:#1D3523;--eq-fg:#4BD96E;--eq-row-bg:#262629;--eq-row-fg:#F5F5F7;--eq-badge:#1D3523;--eq-badge-fg:#4BD96E;
  --diff-bg:#3D201E;--diff-fg:#FF6961;
  --warn-bg:#3A2B18;--warn-fg:#FFB340;--warn-mark:#FF9F0A;
  --err-bg:#3A2B18;--err-fg:#FFB340;--err-mark:#FF9F0A;
  --hdr-bg:#383018;--hdr-fg:#FFD466;--hdr-mark:#FF9F0A;
  --shadow:0 2px 8px rgba(0,0,0,0.35);--jump-ring:#0A84FF;
}
)CSS");
}

QString mediaThemeCssVariables()
{
    return QStringLiteral(R"CSS(:root{--bg:#F5F5F7;--surface:#FFFFFF;--alt:#F5F5F7;--border:rgba(0,0,0,0.08);--border-strong:rgba(0,0,0,0.16);--text:#1D1D1F;--sub:#6E6E73;--accent:#007AFF;--accent-fill:#0066D6;--eq-bg:#EAF9EE;--eq-fg:#156B2F;--diff-bg:#FFF0EF;--diff-fg:#A80010;--warn-bg:#FFF5E6;--warn-fg:#9A5200;--warn-mark:#FF9500;--shadow:0 4px 16px rgba(0,0,0,0.06);}@media(prefers-color-scheme:dark){:root{--bg:#1C1C1E;--surface:#262629;--alt:#2E2E32;--border:rgba(255,255,255,0.09);--border-strong:rgba(255,255,255,0.16);--text:#F5F5F7;--sub:#A1A1A6;--accent:#0A84FF;--accent-fill:#0A84FF;--eq-bg:#1D3523;--eq-fg:#4BD96E;--diff-bg:#3D201E;--diff-fg:#FF6961;--warn-bg:#3A2B18;--warn-fg:#FFB340;--warn-mark:#FF9F0A;--shadow:0 4px 18px rgba(0,0,0,0.35);}}@media print{:root{--bg:#FFFFFF;--surface:#FFFFFF;--alt:#F5F5F7;--border:rgba(0,0,0,0.16);--border-strong:rgba(0,0,0,0.24);--text:#1D1D1F;--sub:#6E6E73;--accent:#007AFF;--accent-fill:#0066D6;--eq-bg:#EAF9EE;--eq-fg:#156B2F;--diff-bg:#FFF0EF;--diff-fg:#A80010;--warn-bg:#FFF5E6;--warn-fg:#9A5200;--warn-mark:#FF9500;--shadow:none;}})CSS");
}

QString render(const ReportShell& shell)
{
    QString html;
    QTextStream s(&html);

    s << QStringLiteral("<!DOCTYPE html><html lang=\"")
      << (i18n::isEnglish() ? QStringLiteral("en") : QStringLiteral("zh-CN"))
      << QStringLiteral("\" data-theme=\"light\"><head><meta charset=\"utf-8\">")
      << QStringLiteral("<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">")
      << QStringLiteral("<title>") << escape(shell.title) << QStringLiteral("</title>");

    // Shared Apple HIG light/dark CSS tokens & interactive toolbar styles.
    s << QStringLiteral("<style>\n") << themeCssVariables() << QStringLiteral(R"CSS(*{box-sizing:border-box;}
body{font-family:-apple-system,BlinkMacSystemFont,'Segoe UI','Microsoft YaHei UI',system-ui,sans-serif;margin:0;padding:18px 20px 64px;color:var(--text);background:var(--bg);line-height:1.45;}
.header{display:flex;align-items:flex-start;justify-content:space-between;gap:16px;flex-wrap:wrap;margin-bottom:14px;}
.header h1{font-size:20px;margin:0 0 2px;font-weight:700;letter-spacing:-.01em;}
.subtitle{font-size:12px;color:var(--text-muted);}
.theme-actions{display:flex;gap:8px;align-items:center;}
.meta{background:var(--surface);border:1px solid var(--border);border-radius:10px;padding:10px 14px;margin-bottom:14px;font-size:12.5px;box-shadow:var(--shadow);display:grid;grid-template-columns:repeat(auto-fit,minmax(280px,1fr));gap:4px 18px;}
.meta-row{display:flex;gap:8px;min-width:0;}
.meta-k{color:var(--text-muted);font-weight:600;white-space:nowrap;flex-shrink:0;}
.meta-v{color:var(--text);word-break:break-all;}
.cards{display:grid;grid-template-columns:repeat(auto-fit,minmax(108px,1fr));gap:10px;margin-bottom:14px;}
.card{background:var(--surface);border:1px solid var(--border);border-radius:10px;padding:9px 12px;box-shadow:var(--shadow);border-top:3px solid var(--border-strong);}
.card.t-diff,.card.t-mod{border-top-color:var(--mod-mark);}
.card.t-left{border-top-color:var(--left-mark);}
.card.t-right{border-top-color:var(--right-mark);}
.card.t-eq{border-top-color:var(--eq-badge-fg);}
.card.t-err{border-top-color:var(--err-mark);}
.card .k{font-size:11.5px;color:var(--text-muted);}
.card .n{font-size:19px;font-weight:700;margin-top:2px;color:var(--text);}
.toolbar{position:sticky;top:0;z-index:20;background:var(--surface);border:1px solid var(--border);border-radius:10px;padding:8px 10px;margin-bottom:10px;box-shadow:var(--shadow);display:flex;flex-wrap:wrap;gap:6px 8px;align-items:center;}
.filters{display:flex;gap:5px;flex-wrap:wrap;align-items:center;}
.btn{border:1px solid var(--border-strong);background:var(--surface-alt);color:var(--text);border-radius:6px;padding:4px 10px;cursor:pointer;font-size:12px;line-height:1.4;transition:background .12s,border-color .12s;}
.btn:hover{background:var(--accent-soft);border-color:var(--accent);}
.btn.active{background:var(--accent-fg);color:#FFFFFF;border-color:var(--accent-fg);font-weight:600;}
html[data-theme="dark"] .btn.active{background:var(--accent);color:#1C1C1E;border-color:var(--accent);font-weight:600;}
.btn-copy{padding:2px 7px;font-size:11px;opacity:.85;}
.search-wrap{display:flex;align-items:center;position:relative;flex:1 1 200px;min-width:160px;max-width:300px;}
.search-input{width:100%;padding:4px 24px 4px 9px;border:1px solid var(--border-strong);border-radius:6px;background:var(--bg);color:var(--text);font-size:12px;outline:none;}
.search-input:focus{border-color:var(--accent);}
.search-clear{position:absolute;right:5px;border:none;background:transparent;color:var(--text-muted);cursor:pointer;font-size:14px;display:none;padding:0 2px;}
.jump-group{display:flex;align-items:center;gap:4px;margin-left:auto;}
.jump-counter{font-size:12px;color:var(--text-muted);font-variant-numeric:tabular-nums;min-width:48px;text-align:center;}
.vis-count{font-size:12px;color:var(--text-muted);white-space:nowrap;}
.minimap{display:flex;gap:2px;height:8px;width:100%;background:var(--bg);border-radius:4px;overflow:hidden;border:1px solid var(--border);margin-bottom:10px;}
.minimap button{flex:1 1 0;min-width:2px;border:none;padding:0;cursor:pointer;background:var(--border);}
.minimap button.m-mod,.minimap button.m-diff{background:var(--mod-mark);}
.minimap button.m-left{background:var(--left-mark);}
.minimap button.m-right{background:var(--right-mark);}
.minimap button.m-minor{background:var(--minor-mark);}
.minimap button.m-err{background:var(--err-mark);}
.minimap button.m-hdr{background:var(--hdr-mark);}
.table-wrap{background:var(--surface);border:1px solid var(--border);border-radius:10px;overflow:auto;box-shadow:var(--shadow);}
table{border-collapse:collapse;width:100%;font-size:12.5px;}
th,td{border-bottom:1px solid var(--border);border-right:1px solid var(--border);padding:6px 9px;text-align:left;vertical-align:top;}
th:last-child,td:last-child{border-right:none;}
th{background:var(--surface-alt);font-weight:600;position:sticky;top:0;z-index:2;color:var(--text);white-space:nowrap;}
.mono{font-family:'Cascadia Mono','Consolas','JetBrains Mono',monospace;white-space:pre-wrap;word-break:break-all;font-size:12px;}
.num{text-align:right;white-space:nowrap;}
.badge{display:inline-block;padding:1px 7px;border-radius:999px;font-size:11.5px;font-weight:600;white-space:nowrap;}
tr.eq td{background:var(--eq-row-bg);color:var(--eq-row-fg);}
tr.eq .badge{background:var(--eq-badge);color:var(--eq-badge-fg);}
tr.mod td{background:var(--mod-bg);color:var(--mod-fg);}
tr.mod .badge{background:var(--mod-bg);color:var(--mod-fg);border:1px solid var(--mod-mark);}
tr.diff td{background:var(--left-bg);color:var(--left-fg);}
tr.diff .badge{background:var(--left-bg);color:var(--left-fg);border:1px solid var(--left-mark);}
tr.left td{background:var(--left-bg);color:var(--left-fg);}
tr.left .badge{background:var(--left-bg);color:var(--left-fg);border:1px solid var(--left-mark);}
tr.right td{background:var(--right-bg);color:var(--right-fg);}
tr.right .badge{background:var(--right-bg);color:var(--right-fg);border:1px solid var(--right-mark);}
tr.minor td{background:var(--minor-bg);color:var(--minor-fg);}
tr.minor .badge{background:var(--minor-bg);color:var(--minor-fg);border:1px solid var(--minor-mark);}
tr.hdr td{background:var(--hdr-bg);color:var(--hdr-fg);}
tr.hdr .badge{background:var(--hdr-bg);color:var(--hdr-fg);border:1px solid var(--hdr-mark);}
tr.err td{background:var(--err-bg);color:var(--err-fg);}
tr.err .badge{background:var(--err-bg);color:var(--err-fg);border:1px solid var(--err-mark);}
tr.jump-active td{box-shadow:inset 0 2px 0 var(--jump-ring),inset 0 -2px 0 var(--jump-ring);}
tr.jump-active td:first-child{box-shadow:inset 3px 0 0 var(--jump-ring),inset 0 2px 0 var(--jump-ring),inset 0 -2px 0 var(--jump-ring);}
details.filediff{background:var(--surface);border:1px solid var(--border);border-radius:8px;margin-top:12px;overflow:hidden;box-shadow:var(--shadow);}
details.filediff summary{padding:8px 12px;background:var(--surface-alt);font-weight:600;cursor:pointer;font-size:12.5px;color:var(--text);}
pre.udiff{margin:0;padding:8px 0;overflow-x:auto;font-family:'Cascadia Mono','Consolas',monospace;font-size:12px;line-height:1.5;}
.dl{display:block;padding:0 12px;white-space:pre;}
.dl.add{background:var(--right-bg);color:var(--right-fg);}
.dl.del{background:var(--left-bg);color:var(--left-fg);}
.dl.hunk{background:var(--accent-soft);color:var(--accent-fg);font-weight:600;}
.dl.hdr{color:var(--text-muted);}
.trunc{padding:6px 12px;background:var(--err-bg);color:var(--err-fg);font-size:12px;}
a.jump{color:var(--accent);text-decoration:none;}
a.jump:hover{text-decoration:underline;}
h2{font-size:15px;margin:20px 0 8px;}
.footer{margin-top:14px;font-size:11.5px;color:var(--text-muted);}
.toast{position:fixed;right:20px;bottom:20px;z-index:50;background:var(--text);color:var(--surface);padding:7px 14px;border-radius:8px;font-size:12.5px;opacity:0;pointer-events:none;transition:opacity .18s;box-shadow:0 4px 12px rgba(0,0,0,.2);}
.toast.show{opacity:1;}
@media print{
  html,html[data-theme="dark"]{
    --bg:#FFFFFF;--surface:#FFFFFF;--surface-alt:#F5F5F7;--border:rgba(0,0,0,0.16);--border-strong:rgba(0,0,0,0.24);
    --text:#1D1D1F;--text-sub:#6E6E73;--text-muted:#6E6E73;--accent:#007AFF;--accent-soft:#E5F1FF;--accent-fg:#0066D6;
    --mod-bg:#FFF5E6;--mod-fg:#9A5200;--mod-mark:#FF9500;
    --left-bg:#FFF0EF;--left-fg:#A80010;--left-mark:#FF3B30;
    --right-bg:#EAF9EE;--right-fg:#156B2F;--right-mark:#34C759;
    --minor-bg:#EDF5FF;--minor-fg:#0052AD;--minor-mark:#007AFF;
    --eq-row-bg:#FFFFFF;--eq-row-fg:#1D1D1F;--eq-badge:#EAF9EE;--eq-badge-fg:#156B2F;
    --err-bg:#FFF5E6;--err-fg:#9A5200;--err-mark:#FF9500;
    --hdr-bg:#FFF9E6;--hdr-fg:#7A5700;--hdr-mark:#FF9500;
    --shadow:none;--jump-ring:#007AFF;
  }
  body{padding:0;}.toolbar,.theme-actions,.minimap,.btn-copy,.toast{display:none!important;}
  .table-wrap,.meta,.card{box-shadow:none;}
}
</style>)CSS");

    s << QStringLiteral("</head><body>");

    // Header + theme toggle + copy visible button
    s << QStringLiteral("<div class=\"header\"><div><h1>") << escape(shell.title) << QStringLiteral("</h1>");
    if (!shell.subtitle.isEmpty()) {
        s << QStringLiteral("<div class=\"subtitle\">") << escape(shell.subtitle) << QStringLiteral("</div>");
    }
    s << QStringLiteral("</div><div class=\"theme-actions\">")
      << i18n::tr("<button type=\"button\" class=\"btn\" id=\"copyVisibleBtn\">复制可见结果</button>")
      << i18n::tr("<button type=\"button\" class=\"btn\" id=\"themeToggleBtn\">深色模式</button>")
      << QStringLiteral("</div></div>");

    // Metadata grid
    if (!shell.meta.isEmpty()) {
        s << QStringLiteral("<div class=\"meta\">");
        for (const MetaItem& m : shell.meta) {
            s << QStringLiteral("<div class=\"meta-row\"><span class=\"meta-k\">") << escape(m.label)
              << QStringLiteral("</span><span class=\"meta-v mono\">") << escape(m.value)
              << QStringLiteral("</span></div>");
        }
        s << QStringLiteral("</div>");
    }

    // Stat cards
    if (!shell.stats.isEmpty()) {
        s << QStringLiteral("<div class=\"cards\">");
        for (const StatCard& c : shell.stats) {
            const QString toneCls = c.tone.isEmpty() ? QString() : QStringLiteral(" t-") + escape(c.tone);
            s << QStringLiteral("<div class=\"card") << toneCls << QStringLiteral("\"><div class=\"k\">")
              << escape(c.label) << QStringLiteral("</div><div class=\"n\">")
              << escape(c.value) << QStringLiteral("</div></div>");
        }
        s << QStringLiteral("</div>");
    }

    // Sticky interactive toolbar
    s << i18n::tr("<div class=\"toolbar\" role=\"region\" aria-label=\"报告筛选与导航工具栏\">");
    if (!shell.filters.isEmpty()) {
        s << QStringLiteral("<div class=\"filters\">");
        for (const FilterChip& f : shell.filters) {
            s << QStringLiteral("<button type=\"button\" class=\"btn filter-btn")
              << (f.active ? QStringLiteral(" active") : QString())
              << QStringLiteral("\" data-filter=\"") << escape(f.key) << QStringLiteral("\">")
              << escape(f.label) << QStringLiteral("</button>");
        }
        s << QStringLiteral("</div>");
    }
    if (shell.hasEqualRows) {
        s << i18n::tr("<button type=\"button\" class=\"btn\" id=\"collapseEqBtn\">折叠相同行</button>");
    }
    if (!shell.extraToolbarHtml.isEmpty()) {
        s << shell.extraToolbarHtml;
    }
    s << QStringLiteral("<div class=\"search-wrap\">")
      << i18n::tr("<input type=\"search\" class=\"search-input\" id=\"searchInput\" placeholder=\"搜索关键字...\" aria-label=\"搜索报告内容\">")
      << i18n::tr("<button type=\"button\" class=\"search-clear\" id=\"searchClear\" title=\"清空搜索\">&times;</button>")
      << QStringLiteral("</div>")
      << QStringLiteral("<span class=\"vis-count\" id=\"visCount\"></span>")
      << QStringLiteral("<div class=\"jump-group\">")
      << i18n::tr("<button type=\"button\" class=\"btn\" id=\"prevDiffBtn\" title=\"上一处差异 (F7 / Alt+↑)\">上一处</button>")
      << QStringLiteral("<span class=\"jump-counter\" id=\"jumpCounter\">0 / 0</span>")
      << i18n::tr("<button type=\"button\" class=\"btn\" id=\"nextDiffBtn\" title=\"下一处差异 (F8 / Alt+↓)\">下一处</button>")
      << QStringLiteral("</div></div>");

    // Diff jump mini-map bar
    s << i18n::tr("<div class=\"minimap\" id=\"diffMinimap\" aria-label=\"差异位置跳转条\"></div>");

    // Main report content
    s << shell.bodyHtml;

    if (!shell.footerNote.isEmpty()) {
        s << QStringLiteral("<div class=\"footer\">") << escape(shell.footerNote) << QStringLiteral("</div>");
    }
    s << QStringLiteral("<div class=\"toast\" id=\"toast\" role=\"status\" aria-live=\"polite\"></div>");

    const QJsonObject jsI18n{
        {QStringLiteral("copyFailed"), i18n::tr("复制失败，请手动选择")},
        {QStringLiteral("lightMode"), i18n::tr("浅色模式")},
        {QStringLiteral("darkMode"), i18n::tr("深色模式")},
        {QStringLiteral("jumpToDiffPrefix"), i18n::tr("跳转到第 ")},
        {QStringLiteral("jumpToDiffSuffix"), i18n::tr(" 处差异")},
        {QStringLiteral("showingPrefix"), i18n::tr("显示 ")},
        {QStringLiteral("showingSuffix"), i18n::tr(" 行")},
        {QStringLiteral("expandEqual"), i18n::tr("展开相同行")},
        {QStringLiteral("collapseEqual"), i18n::tr("折叠相同行")},
        {QStringLiteral("copiedRow"), i18n::tr("已复制当前行")},
        {QStringLiteral("copiedPrefix"), i18n::tr("已复制 ")},
        {QStringLiteral("copiedSuffix"), i18n::tr(" 行")}
    };
    const QString jsI18nLiteral = QString::fromUtf8(
        QJsonDocument(jsI18n).toJson(QJsonDocument::Compact));

    // Offline zero-dependency JS engine
    s << QStringLiteral("<script>\n(function(){\n  const I18N = ") << jsI18nLiteral << QStringLiteral(";\n");
    s << QStringLiteral(R"JS(  const root = document.documentElement;
  const themeBtn = document.getElementById('themeToggleBtn');
  const collapseBtn = document.getElementById('collapseEqBtn');
  const searchInput = document.getElementById('searchInput');
  const searchClear = document.getElementById('searchClear');
  const visCount = document.getElementById('visCount');
  const prevBtn = document.getElementById('prevDiffBtn');
  const nextBtn = document.getElementById('nextDiffBtn');
  const jumpCounter = document.getElementById('jumpCounter');
  const minimap = document.getElementById('diffMinimap');
  const copyVisibleBtn = document.getElementById('copyVisibleBtn');
  const toastEl = document.getElementById('toast');
  const rows = Array.from(document.querySelectorAll('#rows tr[data-k]'));
  const filterBtns = Array.from(document.querySelectorAll('.filter-btn'));

  let activeFilter = 'all';
  const initActive = filterBtns.find(b => b.classList.contains('active'));
  if (initActive) activeFilter = initActive.getAttribute('data-filter') || 'all';
  let collapseEqual = false;
  let searchQuery = '';
  let diffIndices = [];
  let currentDiffPos = -1;
  let toastTimer = 0;

  function showToast(msg){
    if (!toastEl) return;
    toastEl.textContent = msg;
    toastEl.classList.add('show');
    clearTimeout(toastTimer);
    toastTimer = setTimeout(() => toastEl.classList.remove('show'), 1800);
  }

  function copyText(text, label){
    if (navigator.clipboard && window.isSecureContext) {
      navigator.clipboard.writeText(text).then(() => showToast(label)).catch(() => fallbackCopy(text, label));
    } else {
      fallbackCopy(text, label);
    }
  }

  function fallbackCopy(text, label){
    const ta = document.createElement('textarea');
    ta.value = text;
    ta.style.position = 'fixed';
    ta.style.opacity = '0';
    document.body.appendChild(ta);
    ta.select();
    try { document.execCommand('copy'); showToast(label); } catch (e) { showToast(I18N.copyFailed); }
    document.body.removeChild(ta);
  }

  function applyTheme(t){
    root.setAttribute('data-theme', t);
    if (themeBtn) themeBtn.textContent = t === 'dark' ? I18N.lightMode : I18N.darkMode;
    try { localStorage.setItem('compare-report-theme', t); } catch (e) {}
  }

  (function initTheme(){
    let saved = '';
    try { saved = localStorage.getItem('compare-report-theme') || ''; } catch (e) {}
    if (!saved && window.matchMedia && window.matchMedia('(prefers-color-scheme: dark)').matches) {
      saved = 'dark';
    }
    applyTheme(saved === 'dark' ? 'dark' : 'light');
  })();

  if (themeBtn) {
    themeBtn.addEventListener('click', () => {
      applyTheme(root.getAttribute('data-theme') === 'dark' ? 'light' : 'dark');
    });
  }

  function rowMatchesFilter(tr){
    const k = tr.getAttribute('data-k') || '';
    if (collapseEqual && k === 'eq') return false;
    if (activeFilter === 'changed' && k === 'eq') return false;
    if (activeFilter !== 'all' && activeFilter !== 'changed' && k !== activeFilter) return false;
    if (searchQuery) {
      const text = (tr.textContent || '').toLowerCase();
      if (text.indexOf(searchQuery) < 0) return false;
    }
    return true;
  }

  function rebuildMinimap(){
    if (!minimap) return;
    minimap.innerHTML = '';
    if (diffIndices.length === 0) {
      minimap.style.display = 'none';
      return;
    }
    minimap.style.display = 'flex';
    const step = Math.max(1, Math.ceil(diffIndices.length / 160));
    for (let i = 0; i < diffIndices.length; i += step) {
      const tr = rows[diffIndices[i]];
      const k = tr.getAttribute('data-k') || 'diff';
      const btn = document.createElement('button');
      btn.type = 'button';
      btn.className = 'm-' + k;
      btn.title = I18N.jumpToDiffPrefix + (i + 1) + I18N.jumpToDiffSuffix;
      const targetPos = i;
      btn.addEventListener('click', () => jumpToPos(targetPos));
      minimap.appendChild(btn);
    }
  }

  function updateJumpCounter(){
    if (jumpCounter) {
      jumpCounter.textContent = diffIndices.length === 0
        ? '0 / 0'
        : ((currentDiffPos >= 0 ? currentDiffPos + 1 : 0) + ' / ' + diffIndices.length);
    }
  }

  function jumpToPos(pos){
    rows.forEach(r => r.classList.remove('jump-active'));
    if (diffIndices.length === 0) {
      currentDiffPos = -1;
      updateJumpCounter();
      return;
    }
    currentDiffPos = (pos + diffIndices.length) % diffIndices.length;
    const target = rows[diffIndices[currentDiffPos]];
    target.classList.add('jump-active');
    target.scrollIntoView({ behavior: 'smooth', block: 'center' });
    updateJumpCounter();
  }

  function refresh(){
    let visible = 0;
    diffIndices = [];
    rows.forEach((tr, idx) => {
      const show = rowMatchesFilter(tr);
      tr.style.display = show ? '' : 'none';
      if (show) {
        visible++;
        const k = tr.getAttribute('data-k') || '';
        if (k !== 'eq') diffIndices.push(idx);
      }
    });
    if (visCount) visCount.textContent = I18N.showingPrefix + visible + ' / ' + rows.length + I18N.showingSuffix;
    if (currentDiffPos >= diffIndices.length) currentDiffPos = -1;
    rebuildMinimap();
    updateJumpCounter();
  }

  filterBtns.forEach(btn => {
    btn.addEventListener('click', () => {
      filterBtns.forEach(b => b.classList.remove('active'));
      btn.classList.add('active');
      activeFilter = btn.getAttribute('data-filter') || 'all';
      refresh();
    });
  });

  if (collapseBtn) {
    collapseBtn.addEventListener('click', () => {
      collapseEqual = !collapseEqual;
      collapseBtn.classList.toggle('active', collapseEqual);
      collapseBtn.textContent = collapseEqual ? I18N.expandEqual : I18N.collapseEqual;
      refresh();
    });
  }

  if (searchInput) {
    searchInput.addEventListener('input', () => {
      searchQuery = searchInput.value.trim().toLowerCase();
      if (searchClear) searchClear.style.display = searchQuery ? 'block' : 'none';
      refresh();
    });
  }
  if (searchClear && searchInput) {
    searchClear.addEventListener('click', () => {
      searchInput.value = '';
      searchQuery = '';
      searchClear.style.display = 'none';
      refresh();
    });
  }

  if (prevBtn) prevBtn.addEventListener('click', () => jumpToPos(currentDiffPos <= 0 ? diffIndices.length - 1 : currentDiffPos - 1));
  if (nextBtn) nextBtn.addEventListener('click', () => jumpToPos(currentDiffPos + 1));

  document.addEventListener('keydown', e => {
    if (e.key === 'F8' || (e.altKey && e.key === 'ArrowDown')) {
      e.preventDefault();
      jumpToPos(currentDiffPos + 1);
    } else if (e.key === 'F7' || (e.altKey && e.key === 'ArrowUp')) {
      e.preventDefault();
      jumpToPos(currentDiffPos <= 0 ? diffIndices.length - 1 : currentDiffPos - 1);
    } else if (e.key === 'Escape' && document.activeElement === searchInput && searchClear) {
      searchClear.click();
    }
  });

  // Per-row copy buttons
  document.querySelectorAll('[data-copy-row]').forEach(btn => {
    btn.addEventListener('click', e => {
      e.stopPropagation();
      const tr = btn.closest('tr');
      if (!tr) return;
      const cells = Array.from(tr.querySelectorAll('td'))
        .filter(td => !td.classList.contains('copy-col'))
        .map(td => (td.textContent || '').replace(/\s+/g, ' ').trim());
      copyText(cells.join('\t'), I18N.copiedRow);
    });
  });

  if (copyVisibleBtn) {
    copyVisibleBtn.addEventListener('click', () => {
      const visibleRows = rows.filter(tr => tr.style.display !== 'none');
      const lines = visibleRows.map(tr => Array.from(tr.querySelectorAll('td'))
        .filter(td => !td.classList.contains('copy-col'))
        .map(td => (td.textContent || '').replace(/\r?\n/g, ' ').trim())
        .join('\t'));
      copyText(lines.join('\n'), I18N.copiedPrefix + visibleRows.length + I18N.copiedSuffix);
    });
  }

  window.toggleDiffs = function(open){
    document.querySelectorAll('details.filediff').forEach(d => { d.open = open; });
  };

  refresh();
})();
</script></body></html>)JS");

    return html;
}

} // namespace htmlreport2
