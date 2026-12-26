#!/usr/bin/env node
/**
 * docs/build.js — Minimal static site generator for the eenk documentation site.
 *
 * Usage:
 *   node build.js           Build to dist/
 *   node build.js --watch   Rebuild on file change (dev mode, requires chokidar)
 *
 * Dependencies: marked (npm install in docs/)
 */

'use strict';

const fs = require('fs');
const path = require('path');
const https = require('https');
const { marked } = require('marked');

// ── Paths ──────────────────────────────────────────────────────────────────
const DOCS_DIR = __dirname;
const REPO_ROOT = path.resolve(DOCS_DIR, '..');
const DIST_DIR = path.join(DOCS_DIR, 'dist');
const TEMPLATE = path.join(DOCS_DIR, 'template.html');
const CONFIG_PATH = path.join(DOCS_DIR, 'site-config.json');
const FLASHER_SRC = path.join(REPO_ROOT, 'tools/flasher');
const DEVICE_MANAGER_SRC = path.join(REPO_ROOT, 'tools/device-manager');
const ASSETS_SRC = path.join(DOCS_DIR, 'assets');
const ASSETS_EXTRA_SRC = path.join(DOCS_DIR, 'assets-webonly');

// ── Eenky Credits Resolver ─────────────────────────────────────────────────
async function ensureEenkyCredits() {
  const targetPath = path.join(DOCS_DIR, 'pages', 'eenky-credits.md');
  const localSourcePath = path.join(REPO_ROOT, 'tools', 'eenky', 'credits.md');

  // 1. Check if local tools/eenky/credits.md exists
  if (fs.existsSync(localSourcePath)) {
    try {
      const content = fs.readFileSync(localSourcePath, 'utf8');
      ensureDir(path.dirname(targetPath));
      fs.writeFileSync(targetPath, content, 'utf8');
      console.log('  ✓ Using local tools/eenky/credits.md');
      return;
    } catch (e) {
      console.warn(`  ⚠ Could not read local tools/eenky/credits.md: ${e.message}`);
    }
  }

  // 2. Fetch remote credits from GitHub API
  const url = 'https://api.github.com/repos/t0mg/eenky/contents/credits.md';
  const token = process.env.GITHUB_TOKEN || '';

  try {
    const fetchGithub = (fetchUrl) => new Promise((resolve, reject) => {
      const headers = {
        'User-Agent': 'eenk-docs-builder',
        'Accept': 'application/vnd.github.raw+json'
      };
      if (token) headers['Authorization'] = `Bearer ${token}`;

      https.get(fetchUrl, { headers }, (res) => {
        if (res.statusCode >= 300 && res.statusCode < 400 && res.headers.location) {
          return fetchGithub(res.headers.location).then(resolve, reject);
        }
        if (res.statusCode !== 200) {
          return reject(new Error(`HTTP ${res.statusCode}`));
        }
        const chunks = [];
        res.on('data', c => chunks.push(c));
        res.on('end', () => resolve(Buffer.concat(chunks).toString('utf8')));
        res.on('error', reject);
      }).on('error', reject);
    });

    const content = await fetchGithub(url);
    ensureDir(path.dirname(targetPath));
    fs.writeFileSync(targetPath, content, 'utf8');
    console.log('  ✓ Fetched remote eenky credits from GitHub API');
  } catch (err) {
    if (fs.existsSync(targetPath)) {
      console.log('  ✓ Using existing pages/eenky-credits.md');
    } else {
      console.warn(`  ⚠ Could not fetch remote eenky credits: ${err.message}`);
    }
  }
}

// ── Config ─────────────────────────────────────────────────────────────────
const config = JSON.parse(fs.readFileSync(CONFIG_PATH, 'utf8'));
const { site, nav } = config;

// ── marked configuration & heading slugger ──────────────────────────────────
let slugCounts = {};

function resetSlugCounts() {
  slugCounts = {};
}

function slugify(text) {
  const plainText = text.replace(/<[^>]+>/g, '').trim();
  let slug = plainText
    .toLowerCase()
    .replace(/[^\w\s-]/g, '')
    .replace(/\s+/g, '-')
    .replace(/-+/g, '-')
    .replace(/^-|-$/g, '');
  if (!slug) slug = 'section';

  if (slugCounts[slug]) {
    const count = slugCounts[slug];
    slugCounts[slug]++;
    slug = `${slug}-${count}`;
  } else {
    slugCounts[slug] = 1;
  }
  return slug;
}

function renderHeadingAnchor(level, id, text, raw) {
  const plainTitle = (raw || text).replace(/<[^>]+>/g, '').trim().replace(/"/g, '&quot;');
  return `<h${level} id="${id}" class="heading-anchor-group">` +
    `<span class="heading-text">${text}</span>` +
    `<a href="#${id}" class="heading-anchor" aria-label="Link to section: ${plainTitle}" title="Direct link to section">` +
    `<span class="material-symbols-outlined heading-anchor-icon" aria-hidden="true">link_2</span>` +
    `</a>` +
    `</h${level}>\n`;
}

marked.use({
  gfm: true,
  breaks: false,
  renderer: {
    heading(tokenOrText, maybeLevel, maybeRaw) {
      let text, level, raw;
      if (typeof tokenOrText === 'object' && tokenOrText !== null) {
        text = tokenOrText.text;
        level = tokenOrText.depth;
        raw = tokenOrText.raw;
      } else {
        text = tokenOrText;
        level = maybeLevel;
        raw = maybeRaw;
      }
      const id = slugify(raw || text);
      return renderHeadingAnchor(level, id, text, raw || text);
    }
  }
});

// ── Helpers ────────────────────────────────────────────────────────────────
function ensureDir(dir) {
  if (!fs.existsSync(dir)) fs.mkdirSync(dir, { recursive: true });
}

function copyDir(src, dest) {
  ensureDir(dest);
  for (const entry of fs.readdirSync(src, { withFileTypes: true })) {
    const srcPath = path.join(src, entry.name);
    const destPath = path.join(dest, entry.name);
    if (entry.isDirectory()) {
      copyDir(srcPath, destPath);
    } else {
      fs.copyFileSync(srcPath, destPath);
    }
  }
}

/** Compute a relative path from a page's output dir back to the dist root. */
function assetRoot(outFile) {
  const depth = outFile.split('/').length - 1;
  return depth === 0 ? './' : '../'.repeat(depth);
}

/** Compute the canonical URL for a page (clean directory URL without trailing index.html). */
function canonicalUrl(outFile) {
  const clean = outFile === 'index.html' ? '' : outFile.replace(/index\.html$/, '');
  return `${site.baseUrl}/${clean}`;
}

/** Add noindex meta tag to embedded iframe app.html files so search engines index the wrapper pages. */
function injectNoIndex(htmlPath) {
  let content = fs.readFileSync(htmlPath, 'utf8');
  if (!/name=["']robots["']/i.test(content) && /<head[^>]*>/i.test(content)) {
    content = content.replace(/<head([^>]*)>/i, '<head$1>\n  <meta name="robots" content="noindex" />');
    fs.writeFileSync(htmlPath, content, 'utf8');
  }
}

/** Generate JSON-LD structured data for a page. */
function renderJsonLd(page, fullTitle, description, pageUrl, ogImageUrl) {
  let data;
  if (page.id === 'home') {
    data = {
      '@context': 'https://schema.org',
      '@type': 'SoftwareApplication',
      name: 'eenk',
      description,
      applicationCategory: 'UtilitiesApplication',
      operatingSystem: 'ESP32, Xteink X3, Xteink X4, Xteink X4 Classic, Xteink X4 Pro',
      url: pageUrl,
      downloadUrl: `${site.githubUrl}/releases/latest`,
      screenshot: ogImageUrl,
      license: 'https://opensource.org/licenses/MIT',
      sameAs: [site.githubUrl, 'https://github.com/t0mg/eenky'],
      offers: {
        '@type': 'Offer',
        price: '0',
        priceCurrency: 'USD'
      }
    };
  } else {
    data = {
      '@context': 'https://schema.org',
      '@type': 'WebPage',
      name: fullTitle,
      description,
      url: pageUrl,
      isPartOf: {
        '@type': 'WebSite',
        name: 'eenk',
        url: `${site.baseUrl}/`
      }
    };
    if (page.id === 'eenky') {
      data.mainEntity = {
        '@type': 'SoftwareApplication',
        name: 'eenky IDE',
        applicationCategory: 'DeveloperApplication',
        url: pageUrl,
        sameAs: 'https://github.com/t0mg/eenky',
        license: 'https://opensource.org/licenses/MIT',
        offers: {
          '@type': 'Offer',
          price: '0',
          priceCurrency: 'USD'
        }
      };
    }
  }
  return JSON.stringify(data, null, 2).replace(/<\//g, '<\\/');
}

/** Generate sitemap.xml for all navigation pages. */
function renderSitemap() {
  const urls = nav.map(page => `  <url>\n    <loc>${canonicalUrl(page.out)}</loc>\n  </url>`).join('\n');
  return `<?xml version="1.0" encoding="UTF-8"?>\n<urlset xmlns="http://www.sitemaps.org/schemas/sitemap/0.9">\n${urls}\n</urlset>\n`;
}

/** Generate robots.txt pointing to sitemap.xml. */
function renderRobotsTxt() {
  return [
    'User-agent: *',
    'Allow: /',
    'Disallow: /flasher/app.html',
    'Disallow: /device-manager/app.html',
    '',
    `Sitemap: ${site.baseUrl}/sitemap.xml`,
    ''
  ].join('\n');
}

/** Build the <nav> items HTML for a given active page id. */
function buildNavItems(activeId) {
  return nav.map(item => {
    const isActive = item.id === activeId;
    const classes = [
      isActive ? 'active' : ''
    ].filter(Boolean).join(' ');
    const href = item.out;
    return `<li><a href="${href}"${classes ? ` class="${classes}"` : ''} aria-current="${isActive ? 'page' : 'false'}">${item.title}</a></li>`;
  }).join('\n      ');
}

/** Read a Markdown file and convert to HTML. */
function mdToHtml(filePath) {
  const raw = fs.readFileSync(filePath, 'utf8');
  return marked.parse(raw);
}

/** Generate HTML cards grid from catalog.json */
function generateCatalogGrid(catalogJsonPath) {
  if (!fs.existsSync(catalogJsonPath)) return '';
  const catalog = JSON.parse(fs.readFileSync(catalogJsonPath, 'utf8'));
  const cards = Object.entries(catalog).map(([slug, story]) => {
    const thumbHtml = story.thumbnail
      ? `<img class="story-card-thumbnail" src="${story.thumbnail}" alt="${story.title}"/>`
      : '';

    const websiteLink = story.website || story.url || story.link || null;
    let websiteHost = '';
    if (websiteLink) {
      try {
        websiteHost = new URL(websiteLink).hostname.replace(/^www\./, '');
      } catch (_) {
        websiteHost = 'Website';
      }
    }
    const hasFiles = Array.isArray(story.files) && story.files.length > 0;
    const customAction = story.action && story.action.href && story.action.label ? story.action : null;

    let installBtn = '';
    if (hasFiles) {
      installBtn = `<a href="../device-manager/?story=${encodeURIComponent(slug)}" data-metric-story="${slug}" data-metric-action="install" class="btn btn-primary" style="text-decoration:none;">
        <span class="material-symbols-outlined">bolt</span>
        <span class="btn-label">Install</span>
      </a>`;
    } else if (customAction) {
      const actionIcon = customAction.icon || 'bolt';
      const externalAttrs = /^https?:\/\//i.test(customAction.href) ? ' target="_blank" rel="noopener noreferrer"' : '';
      let actionHref = customAction.href;
      if (actionHref.startsWith('../device-manager/?') && !actionHref.includes('catalog=')) {
        actionHref += `&catalog=${encodeURIComponent(slug)}`;
      }
      installBtn = `<a href="${actionHref}"${externalAttrs} data-metric-story="${slug}" data-metric-action="action" class="btn btn-primary" style="text-decoration:none;">
        <span class="material-symbols-outlined">${actionIcon}</span>
        <span class="btn-label">${customAction.label}</span>
      </a>`;
    }

    const websiteBtnClass = installBtn ? 'btn-secondary' : 'btn-primary';
    const websiteBtn = websiteLink
      ? `<a href="${websiteLink}" target="_blank" rel="noopener noreferrer" class="btn ${websiteBtnClass}" title="${websiteHost}">
        <span class="material-symbols-outlined">open_in_new</span>
        <span class="btn-label">${websiteHost}</span>
      </a>`
      : '';

    const id = slugify(slug || story.title);
    const titleHeading = renderHeadingAnchor(3, id, story.title, story.title).trim();

    return `<div class="story-card">
${titleHeading}
${thumbHtml}
<p>By <strong>${story.author || 'Unknown'}</strong></p>
<p>${story.description || ''}</p>
<div class="story-card-footer">
${installBtn}
${websiteBtn}
</div>
</div>`;
  }).join('\n\n');

  return `<div class="stories-grid">\n${cards}\n</div>`;
}

/** Resolve all nav href paths relative to output location. */
function resolveNavHrefs(navHtml, assetRootPrefix) {
  // Replace plain out paths with correct relative paths
  return nav.reduce((html, item) => {
    return html.replaceAll(`href="${item.out}"`, `href="${assetRootPrefix}${item.out.replace("index.html", "")}"`);
  }, navHtml);
}

// ── Build ──────────────────────────────────────────────────────────────────
async function build() {
  console.log('📦 Building eenk documentation site...');
  ensureDir(DIST_DIR);

  await ensureEenkyCredits();

  const templateHtml = fs.readFileSync(TEMPLATE, 'utf8');

  // 1. Copy assets/
  copyDir(ASSETS_SRC, path.join(DIST_DIR, 'assets'));
  copyDir(ASSETS_EXTRA_SRC, path.join(DIST_DIR, 'assets'));
  console.log('  ✓ Copied assets/ (with extras)');

  // 2. Copy flasher/ and device-manager/ (portable modules, live in repo root)
  if (fs.existsSync(FLASHER_SRC)) {
    copyDir(FLASHER_SRC, path.join(DIST_DIR, 'flasher'));
    const flasherIndex = path.join(DIST_DIR, 'flasher', 'index.html');
    const flasherApp = path.join(DIST_DIR, 'flasher', 'app.html');
    if (fs.existsSync(flasherIndex)) {
      fs.renameSync(flasherIndex, flasherApp);
      injectNoIndex(flasherApp);
    }
    console.log('  ✓ Copied flasher/');
  } else {
    console.warn('  ⚠ flasher/ directory not found — skipping');
  }

  if (fs.existsSync(DEVICE_MANAGER_SRC)) {
    copyDir(DEVICE_MANAGER_SRC, path.join(DIST_DIR, 'device-manager'));
    const dmIndex = path.join(DIST_DIR, 'device-manager', 'index.html');
    const dmApp = path.join(DIST_DIR, 'device-manager', 'app.html');
    if (fs.existsSync(dmIndex)) {
      fs.renameSync(dmIndex, dmApp);
      injectNoIndex(dmApp);
    }
    console.log('  ✓ Copied device-manager/');
  } else {
    console.warn('  ⚠ device-manager/ directory not found — skipping');
  }

  // 2.5 Copy catalog.json if present
  const catalogPath = path.join(DOCS_DIR, 'catalog.json');
  if (fs.existsSync(catalogPath)) {
    fs.copyFileSync(catalogPath, path.join(DIST_DIR, 'catalog.json'));
    const dmDir = path.join(DIST_DIR, 'device-manager');
    if (fs.existsSync(dmDir)) {
      fs.copyFileSync(catalogPath, path.join(dmDir, 'catalog.json'));
    }
    console.log('  ✓ Copied catalog.json');
  }

  // 3. Build each page
  for (const page of nav) {
    const outFile = page.out;
    const assetPfx = assetRoot(outFile);
    const outPath = path.join(DIST_DIR, outFile);

    ensureDir(path.dirname(outPath));

    let bodyHtml = '';
    let bodyClass = '';

    if (page.external) {
      bodyClass = ' class="is-module"';
      bodyHtml = `<iframe src="app.html" title="${page.title}" class="module-iframe" allow="serial"></iframe>`;
      console.log(`  ✓ External module wrapper: ${page.id} (${outFile})`);
    } else {
      resetSlugCounts();
      // Read primary markdown
      let mdContent = fs.readFileSync(path.join(DOCS_DIR, page.src), 'utf8');

      // Append any extra markdown files (e.g. WritingForEenk.md into eenky page)
      if (page.importAppend) {
        for (const rel of page.importAppend) {
          const appendPath = path.resolve(DOCS_DIR, rel);
          if (fs.existsSync(appendPath)) {
            const appendMd = fs.readFileSync(appendPath, 'utf8');
            mdContent += '\n\n<div class="page-content">\n\n' + appendMd + '\n\n</div>';
          } else {
            console.warn(`  ⚠ importAppend file not found: ${appendPath}`);
          }
        }
      }

      if (mdContent.includes('<!-- CATALOG_GRID -->')) {
        const catalogPath = path.join(DOCS_DIR, 'catalog.json');
        mdContent = mdContent.replace('<!-- CATALOG_GRID -->', generateCatalogGrid(catalogPath));
      }

      bodyHtml = marked.parse(mdContent);
    }

    // Build nav items with correct relative hrefs
    const rawNavItems = buildNavItems(page.id);
    const navItems = resolveNavHrefs(rawNavItems, assetPfx);

    // Inject into template
    const fullTitle = page.fullTitle || `${page.title} — ${site.title}`;
    const description = page.description || site.description;
    const pageUrl = canonicalUrl(outFile);
    const ogImageUrl = `${site.baseUrl}/assets/images/x4pro.png`;
    const jsonLd = renderJsonLd(page, fullTitle, description, pageUrl, ogImageUrl);
    const metricsEndpoint = process.env.METRICS_ENDPOINT || site.metricsEndpoint || '';
    let html = templateHtml
      .replaceAll('{{BODY_CLASS}}', bodyClass)
      .replaceAll('{{PAGE_ID}}', page.id)
      .replaceAll('{{PAGE_TITLE}}', page.title)
      .replaceAll('{{FULL_TITLE}}', fullTitle)
      .replaceAll('{{PAGE_DESCRIPTION}}', description)
      .replaceAll('{{CANONICAL_URL}}', pageUrl)
      .replaceAll('{{OG_IMAGE_URL}}', ogImageUrl)
      .replaceAll('{{JSON_LD}}', jsonLd)
      .replaceAll('{{ASSET_ROOT}}', assetPfx)
      .replaceAll('{{SITE_ROOT}}', assetPfx)
      .replaceAll('{{GITHUB_URL}}', site.githubUrl)
      .replaceAll('{{METRICS_ENDPOINT}}', metricsEndpoint)
      .replaceAll('{{NAV_ITEMS}}', navItems)
      .replaceAll('{{PAGE_CONTENT}}', bodyHtml);

    fs.writeFileSync(outPath, html, 'utf8');
    console.log(`  ✓ Built ${outFile}`);
  }

  // 4. Write sitemap.xml & robots.txt
  fs.writeFileSync(path.join(DIST_DIR, 'sitemap.xml'), renderSitemap(), 'utf8');
  fs.writeFileSync(path.join(DIST_DIR, 'robots.txt'), renderRobotsTxt(), 'utf8');
  console.log('  ✓ Generated sitemap.xml & robots.txt');

  console.log(`\n✅ Site built to dist/ — ${nav.length} pages processed`);
}

// ── Entry ──────────────────────────────────────────────────────────────────
build().catch(err => {
  console.error('❌ Build failed:', err);
  process.exit(1);
});
