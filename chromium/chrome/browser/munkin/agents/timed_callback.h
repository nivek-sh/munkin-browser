// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_MUNKIN_AGENTS_TIMED_CALLBACK_H_
#define CHROME_BROWSER_MUNKIN_AGENTS_TIMED_CALLBACK_H_

#include <optional>
#include <utility>

#include "base/functional/bind.h"
#include "base/functional/callback.h"
#include "base/location.h"
#include "base/memory/ref_counted.h"
#include "base/task/sequenced_task_runner.h"
#include "base/time/time.h"

namespace munkin {

// Returns what to run with the answer of a page. If nobody does it before
// `time`, `callback` runs with no value, and the answer isn't expected anymore.
template <typename T>
base::RepeatingCallback<void(std::optional<T>)> AnswerBefore(
    base::TimeDelta time,
    base::OnceCallback<void(std::optional<T>)> callback) {
  using Shared =
      base::RefCountedData<base::OnceCallback<void(std::optional<T>)>>;
  const auto run = base::BindRepeating(
      [](const scoped_refptr<Shared>& shared, std::optional<T> answer) {
        if (shared->data) {
          std::move(shared->data).Run(std::move(answer));
        }
      },
      base::MakeRefCounted<Shared>(std::move(callback)));
  base::SequencedTaskRunner::GetCurrentDefault()->PostDelayedTask(
      FROM_HERE, base::BindOnce(run, std::nullopt), time);
  return run;
}

}  // namespace munkin

#endif  // CHROME_BROWSER_MUNKIN_AGENTS_TIMED_CALLBACK_H_
