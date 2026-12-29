// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

import type {TemplateResult} from 'chrome://resources/lit/v3_0/lit.rollup.js';
import {html, nothing} from 'chrome://resources/lit/v3_0/lit.rollup.js';

// Shows the Markdown of the answers. Everything ends up as text or as one of
// the elements below, so an answer can't add anything else to the page. Images
// and HTML are shown as they were written.

type Content = TemplateResult|string|typeof nothing;

const LIST_ITEM = /^(\s*)([-*+]|\d{1,9}[.)])\s+(.*)$/;
const FENCE = /^\s*(```|~~~)/;
const HEADING = /^\s{0,3}(#{1,6})\s+(.*?)\s*#*\s*$/;
const RULE = /^\s{0,3}([-*_])(\s*\1){2,}\s*$/;
const QUOTE = /^\s{0,3}>\s?/;
const TABLE_RULE = /^\s*\|?\s*:?-+:?\s*(\|\s*:?-+:?\s*)*\|?\s*$/;

// In order of what goes first when two of them could start at the same place.
const INLINE = new RegExp(
    [
      '(`+)(?<code>.+?)\\1(?!`)',
      '(?<image>!)?\\[(?<label>[^\\]\\n]+)\\]\\((?<href>[^\\s)]+)' +
          '(?:\\s+"[^"]*")?\\)',
      '\\*\\*(?<bold>\\S(?:.*?\\S)?)\\*\\*',
      '(?<![\\w])__(?<bold2>\\S(?:.*?\\S)?)__(?!\\w)',
      '\\*(?<italic>[^\\s*](?:[^*]*?[^\\s*])?)\\*',
      '(?<![\\w])_(?<italic2>[^\\s_](?:[^_]*?[^\\s_])?)_(?!\\w)',
      '~~(?<strike>\\S(?:.*?\\S)?)~~',
      '(?<url>https?:\\/\\/[^\\s<>"\'`]+)',
      '\\\\(?<escaped>[\\\\`*_{}\\[\\]()#+\\-.!|~>])',
    ].join('|'),
    's');

export function isWebUrl(url: string): boolean {
  return URL.canParse(url) && ['http:', 'https:'].includes(new URL(url).protocol);
}

function link(url: string, content: Content[]): TemplateResult {
  return html`<a href="${url}" title="${url}">${content}</a>`;
}

function inline(text: string, depth: number = 0): Content[] {
  const parts: Content[] = [];
  while (text) {
    const match = depth < 6 ? INLINE.exec(text) : null;
    if (!match) {
      parts.push(text);
      break;
    }
    if (match.index > 0) {
      parts.push(text.slice(0, match.index));
    }
    let end = match.index + match[0].length;
    const groups = match.groups!;
    const bold = groups['bold'] ?? groups['bold2'];
    const italic = groups['italic'] ?? groups['italic2'];
    if (groups['code'] !== undefined) {
      parts.push(html`<code>${groups['code'].trim() || groups['code']}</code>`);
    } else if (groups['label'] !== undefined) {
      const href = groups['href']!;
      parts.push(
          !groups['image'] && isWebUrl(href) ?
              link(href, inline(groups['label'], depth + 1)) :
              match[0]);
    } else if (bold !== undefined) {
      parts.push(html`<strong>${inline(bold, depth + 1)}</strong>`);
    } else if (italic !== undefined) {
      parts.push(html`<em>${inline(italic, depth + 1)}</em>`);
    } else if (groups['strike'] !== undefined) {
      parts.push(html`<s>${inline(groups['strike'], depth + 1)}</s>`);
    } else if (groups['url'] !== undefined) {
      // What ends the sentence isn't part of the address.
      let url = groups['url'].replace(/[.,;:!?*_]+$/, '');
      if (url.endsWith(')') && !url.includes('(')) {
        url = url.slice(0, -1);
      }
      end = match.index + url.length;
      parts.push(isWebUrl(url) ? link(url, [url]) : url);
    } else {
      parts.push(groups['escaped']!);
    }
    text = text.slice(end);
  }
  return parts;
}

function cells(row: string): string[] {
  return row.trim()
      .replace(/^\||(?<!\\)\|$/g, '')
      .split(/(?<!\\)\|/)
      .map(cell => cell.trim().replaceAll('\\|', '|'));
}

function indentOf(line: string): number {
  return line.replaceAll('\t', '    ').search(/\S|$/);
}

function list(lines: string[], depth: number): TemplateResult {
  const first = LIST_ITEM.exec(lines[0]!)!;
  const start = parseInt(first[2]!, 10);
  const base = indentOf(lines[0]!);
  const items: string[][] = [];
  for (const line of lines) {
    const match = LIST_ITEM.exec(line);
    if (match && indentOf(line) <= base + 1) {
      items.push([match[3]!]);
    } else {
      items.at(-1)!.push(line);
    }
  }
  const content = items.map(item => {
    const rest = item.slice(1);
    const indent = Math.min(...rest.filter(line => line.trim()).map(indentOf));
    const all =
        [item[0]!, ...rest.map(line => line.replaceAll('\t', '    ')
                                           .slice(indent))];
    return html`<li>${blocks(all, depth + 1, /*isTight=*/ true)}</li>`;
  });
  return isNaN(start) ? html`<ul>${content}</ul>` :
                        html`<ol start="${start}">${content}</ol>`;
}

function blocks(
    lines: string[], depth: number = 0, isTight: boolean = false): Content[] {
  const result: Content[] = [];
  let paragraph: string[] = [];
  const endParagraph = () => {
    if (paragraph.length) {
      const content = paragraph.flatMap(
          (line, i) => i ? [html`<br>`, ...inline(line)] : inline(line));
      result.push(isTight ? html`${content}` : html`<p>${content}</p>`);
      paragraph = [];
    }
  };
  for (let i = 0; i < lines.length; ++i) {
    const line = lines[i]!;
    const heading = HEADING.exec(line);
    if (FENCE.test(line)) {
      endParagraph();
      const mark = FENCE.exec(line)![1]!;
      const code: string[] = [];
      while (++i < lines.length && !lines[i]!.trim().startsWith(mark)) {
        code.push(lines[i]!);
      }
      result.push(html`<pre><code>${code.join('\n')}</code></pre>`);
    } else if (!line.trim()) {
      endParagraph();
    } else if (heading) {
      endParagraph();
      // The size is the same for all of them, because the column is narrow.
      result.push(html`<h3>${inline(heading[2]!)}</h3>`);
    } else if (RULE.test(line)) {
      endParagraph();
      result.push(html`<hr>`);
    } else if (QUOTE.test(line) && depth < 6) {
      endParagraph();
      const quoted: string[] = [];
      for (; i < lines.length && QUOTE.test(lines[i]!); ++i) {
        quoted.push(lines[i]!.replace(QUOTE, ''));
      }
      --i;
      result.push(
          html`<blockquote>${blocks(quoted, depth + 1)}</blockquote>`);
    } else if (LIST_ITEM.test(line) && depth < 6) {
      endParagraph();
      const items: string[] = [];
      const isOrdered = /^\s*\d/.test(line);
      const base = indentOf(line);
      for (; i < lines.length; ++i) {
        const next = lines[i]!;
        if (!next.trim()) {
          // A list goes on after an empty line only if what follows is in it.
          const after = lines.slice(i + 1).find(line => line.trim());
          if (!after || (indentOf(after) <= base + 1 &&
                         !(LIST_ITEM.test(after) &&
                           /^\s*\d/.test(after) === isOrdered))) {
            break;
          }
        } else if (
            items.length && indentOf(next) <= base &&
            (!LIST_ITEM.test(next) || /^\s*\d/.test(next) !== isOrdered)) {
          break;
        }
        items.push(next);
      }
      --i;
      result.push(list(items, depth));
    } else if (
        line.includes('|') && i + 1 < lines.length &&
        lines[i + 1]!.includes('-') && TABLE_RULE.test(lines[i + 1]!)) {
      endParagraph();
      const header = cells(line);
      const rows: string[][] = [];
      for (i += 2; i < lines.length && lines[i]!.includes('|'); ++i) {
        rows.push(cells(lines[i]!));
      }
      --i;
      result.push(html`<div class="table"><table>
        <thead><tr>${header.map(cell => html`<th>${inline(cell)}</th>`)}</tr>
        </thead>
        <tbody>${rows.map(row => html`
          <tr>${row.map(cell => html`<td>${inline(cell)}</td>`)}</tr>`)}
        </tbody>
      </table></div>`);
    } else {
      paragraph.push(line.trim());
    }
  }
  endParagraph();
  return result;
}

export function renderMarkdown(text: string): Content[] {
  return blocks(text.split(/\r?\n/));
}
