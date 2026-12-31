// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

// Returns a time like "4 min", or an empty string if it's less than a minute.
export function describeDuration(milliseconds: number): string {
  const minutes = Math.floor(milliseconds / 60000);
  const describe = (value: number, unit: string) =>
      new Intl
          .NumberFormat(
              document.documentElement.lang,
              {style: 'unit', unit, unitDisplay: 'short'})
          .format(value);
  return [
    minutes >= 60 ? describe(Math.floor(minutes / 60), 'hour') : '',
    minutes % 60 ? describe(minutes % 60, 'minute') : '',
  ].filter(text => text).join(' ');
}
