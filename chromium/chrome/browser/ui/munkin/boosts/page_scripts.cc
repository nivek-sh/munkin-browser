// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/boosts/page_scripts.h"

#include <string_view>

#include "base/json/string_escape.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/utf_string_conversions.h"

namespace munkin {

namespace {

// How to describe parts of a page in a way that's likely to work the next time.
constexpr std::string_view kParts = R"js(
  const count = selector => document.querySelectorAll(selector).length;
  const isPlain = word => /^[A-Za-z_][\w-]{0,49}$/.test(word);
  // Written by a tool, so it changes with each version of the site.
  const isMade = word => /\d{3,}|^(css|sc|jss|emotion|ember|react)-|__\w*\d\w*$|--?[a-z]*\d+[a-z]+\w*$/i.test(word);
  // Only there for a while.
  const isState = word => /^(is|has|js)-|(^|[-_])(active|hover|focus(ed)?|open(ed)?|closed?|selected|visible|hidden|loading|loaded|expanded|collapsed|stuck|show|shown|in|out)$/i.test(word);
  const isGood = word => isPlain(word) && !isMade(word) && !isState(word);

  // Returns selectors for `element` alone, from the most to the least specific.
  const describe = element => {
    const found = [];
    const tag = element.localName;
    if (!/^[a-z][\w-]*$/.test(tag)) {
      return ['*'];
    }
    if (isGood(element.id)) {
      found.push('#' + element.id);
    }
    for (const name of ['data-testid', 'data-test', 'data-component', 'itemprop', 'role', 'name']) {
      const value = element.getAttribute(name);
      if (value && /^[\w .:\/-]{1,60}$/.test(value) && !isMade(value)) {
        found.push(`${tag}[${name}="${value}"]`);
      }
    }
    const classes = [...element.classList].filter(isGood).slice(0, 3);
    for (let i = classes.length; i > 0; --i) {
      found.push(tag + classes.slice(0, i).map(name => '.' + name).join(''));
    }
    found.push(tag);
    return found;
  };

  // Returns a selector that only matches `element`. In other pages of the site
  // it may match more, so names of tags alone aren't enough: "h2" would be all
  // the titles.
  const findSelector = element => {
    let path = '';
    for (let node = element; node && node !== document.documentElement; node = node.parentElement) {
      const options = describe(node);
      for (const option of options) {
        if (option !== '*' && /[#.[]/.test(option) && count(option + path) === 1) {
          return option + path;
        }
      }
      if (node === document.body) {
        return 'body' + path;
      }
      const siblings = node.parentElement ? [...node.parentElement.children] : [node];
      let step = options.find(option => option[0] !== '#' && siblings.filter(other => other.matches(option)).length === 1);
      if (!step) {
        const same = siblings.filter(other => other.localName === node.localName);
        step = `${options.at(-1) === '*' ? '*' : options.find(option => option[0] !== '#')}` +
            (options.at(-1) === '*' ? `:nth-child(${siblings.indexOf(node) + 1})` : `:nth-of-type(${same.indexOf(node) + 1})`);
      }
      path = ' > ' + step + path;
    }
    return null;
  };

  // Returns a selector for `element` and the ones that look like it, or null.
  const findSimilar = (element, selector) => {
    const options = describe(element).filter(option => option.includes('.') || option.includes('[') || element.localName.includes('-'));
    const wide = selector.replace(/:nth-(of-type|child)\(\d+\)/g, '');
    if (wide !== selector) {
      options.push(wide);
    }
    for (const option of options) {
      const matches = [...document.querySelectorAll(option)];
      if (matches.length > 1 && matches.length <= 1000 && matches.includes(element)) {
        return {similar: option, count: matches.length};
      }
    }
    return null;
  };

  const shorten = text => (text || '').replace(/\s+/g, ' ').trim().slice(0, 60);
  const findName = element => shorten(element.getAttribute('aria-label')) ||
      shorten(element.querySelector('h1,h2,h3,h4,h5,h6')?.textContent) ||
      shorten(element.innerText) || shorten(element.getAttribute('alt')) || shorten(element.getAttribute('title')) ||
      shorten(element.querySelector('img[alt]')?.getAttribute('alt'));

  const isWhole = element => !element || element === document.documentElement || element === document.body;
  const tell = element => {
    const selector = isWhole(element) ? null : findSelector(element);
    return selector && {selector, name: findName(element), ...findSimilar(element, selector)};
  };

  // Returns what someone who points at `element` sees there: often it's inside
  // others that are just as big.
  const getWhole = element => {
    element = element.closest('svg') || element;
    const box = element.getBoundingClientRect();
    const isSame = other => ['left', 'top', 'right', 'bottom'].every(side => Math.abs(other[side] - box[side]) <= 2);
    while (!isWhole(element.parentElement) && isSame(element.parentElement.getBoundingClientRect())) {
      element = element.parentElement;
    }
    return element;
  };
)js";

constexpr std::string_view kPick = R"js(
  globalThis.munkinStopPicking?.();
  return new Promise(resolve => {
    // It covers the page, so that it doesn't notice the mouse.
    const cover = document.createElement('div');
    cover.popover = 'manual';
    cover.style.cssText = 'all:initial!important;position:fixed!important;inset:0!important;width:100vw!important;height:100vh!important;background:none!important;cursor:crosshair!important;overflow:hidden!important;z-index:2147483647!important';
    const shadow = cover.attachShadow({mode: 'closed'});
    const box = document.createElement('div');
    box.style.cssText = 'position:absolute;box-sizing:border-box;border:2px solid #ff5d8f;border-radius:4px;background:rgb(255 93 143/.2);display:none;pointer-events:none';
    const label = document.createElement('div');
    label.textContent = help;
    label.style.cssText = 'position:absolute;left:50%;bottom:16px;transform:translateX(-50%);max-width:90vw;padding:7px 12px;border-radius:8px;background:#23212b;color:#f5f3fa;font:13px system-ui,sans-serif;box-shadow:0 4px 18px rgb(0 0 0/.4);pointer-events:none';
    shadow.append(box, label);

    let chosen = null;
    // The parts inside the chosen one that it came from.
    let inner = [];
    const point = element => {
      chosen = isWhole(element) ? null : element;
      box.style.display = chosen ? 'block' : 'none';
      if (chosen) {
        const bounds = chosen.getBoundingClientRect();
        box.style.left = bounds.left + 'px';
        box.style.top = bounds.top + 'px';
        box.style.width = bounds.width + 'px';
        box.style.height = bounds.height + 'px';
      }
    };
    const pointAt = event => {
      const below = document.elementsFromPoint(event.clientX, event.clientY).find(element => element !== cover);
      inner = [];
      point(below && !isWhole(below) ? getWhole(below) : null);
    };
    const end = result => {
      for (const [type, listener] of listeners) {
        window.removeEventListener(type, listener, true);
      }
      cover.remove();
      delete globalThis.munkinStopPicking;
      resolve(result);
    };
    const take = event => {
      event.preventDefault();
      event.stopImmediatePropagation();
    };
    const listeners = [
      ['pointermove', event => { if (event.isTrusted) pointAt(event); }],
      ['scroll', () => point(chosen?.isConnected ? chosen : null)],
      ['pointerdown', take], ['pointerup', take], ['mousedown', take], ['mouseup', take],
      ['contextmenu', event => { take(event); if (event.isTrusted) end(null); }],
      ['click', event => {
        take(event);
        if (event.isTrusted) {
          if (!chosen) pointAt(event);
          if (chosen) end(tell(chosen));
        }
      }],
      ['keydown', event => {
        if (!event.isTrusted || !['Escape', 'Enter', 'ArrowUp', 'ArrowDown'].includes(event.key)) return;
        take(event);
        if (event.key === 'Escape') {
          end(null);
        } else if (event.key === 'Enter' && chosen) {
          end(tell(chosen));
        } else if (event.key === 'ArrowUp' && chosen && !isWhole(chosen.parentElement)) {
          inner.push(chosen);
          point(getWhole(chosen.parentElement));
        } else if (event.key === 'ArrowDown' && inner.length) {
          point(inner.pop());
        }
      }],
    ];
    for (const [type, listener] of listeners) {
      window.addEventListener(type, listener, {capture: true, passive: false});
    }
    globalThis.munkinStopPicking = () => end(null);
    // What's outside a modal dialog doesn't get the mouse.
    ([...document.querySelectorAll('dialog:modal')].at(-1) || document.documentElement).append(cover);
    cover.showPopover();
  });
)js";

constexpr std::string_view kPartAt = R"js(
  const scale = innerWidth / viewWidth;
  const element = document.elementFromPoint(x * scale, y * scale);
  return isWhole(element) ? null : tell(getWhole(element));
)js";

// Goes through the page by levels, because the first ones say more, and tells
// repeated parts only once.
constexpr std::string_view kOutline = R"js(
  const lines = [];
  let size = 0;
  let level = document.body ? [document.body] : [];
  while (level.length && lines.length < 300 && size < 20000) {
    const next = [];
    for (const parent of level) {
      const known = new Map();
      for (const element of parent.children) {
        if (/^(script|style|link|meta|noscript|template|br|option|path|g)$/.test(element.localName)) continue;
        const box = element.getBoundingClientRect();
        if (box.width < 16 || box.height < 12) {
          // Nothing of its own, but maybe what it has.
          next.push(element);
          continue;
        }
        const kind = describe(element).find(option => option[0] !== '#');
        const line = kind.length > element.localName.length && known.get(kind);
        if (line) {
          ++line.count;
          continue;
        }
        next.push(element);
        const selector = findSelector(element);
        if (!selector || lines.length >= 300 || size >= 20000) continue;
        const text = shorten(element.innerText).slice(0, 40);
        const added = {text: `${selector} | ${Math.round(box.width)}x${Math.round(box.height)} | ${text}`, count: 1, kind};
        size += added.text.length;
        known.set(kind, added);
        lines.push(added);
      }
    }
    level = next;
  }
  return lines.map(line => line.count > 1 ? `${line.text} | ${line.count} like this: ${line.kind}` : line.text).join('\n');
)js";

std::u16string Wrap(std::initializer_list<std::string_view> parts) {
  std::string script = "(() => {'use strict';";
  for (std::string_view part : parts) {
    script += part;
  }
  script += "})()";
  return base::UTF8ToUTF16(script);
}

}  // namespace

std::u16string GetPickScript(const std::u16string& help) {
  return Wrap(
      {"const help = ", base::GetQuotedJSONString(help), ";", kParts, kPick});
}

std::u16string GetStopPickingScript() {
  return u"globalThis.munkinStopPicking?.(); null";
}

std::u16string GetPartAtScript(int x, int y, int view_width) {
  return Wrap({"const x = ", base::NumberToString(x),
               ", y = ", base::NumberToString(y), ", viewWidth = ",
               base::NumberToString(view_width), ";", kParts, kPartAt});
}

std::u16string GetOutlineScript() {
  return Wrap({kParts, kOutline});
}

}  // namespace munkin
