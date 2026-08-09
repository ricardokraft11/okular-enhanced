"""Small fixture helpers for render-diff-aware unittest tests."""

from functools import wraps

from .render_diff import assert_render_diff


def render_diff_pair(expected, actual, **options):
    pair = {"expected": expected, "actual": actual}
    pair.update(options)
    return pair


def _pairs_from_result(result):
    if result is None:
        return []
    if isinstance(result, dict):
        return [result]
    if isinstance(result, tuple) and len(result) == 2:
        return [render_diff_pair(result[0], result[1])]
    if isinstance(result, list):
        pairs = []
        for item in result:
            pairs.extend(_pairs_from_result(item))
        return pairs
    raise AssertionError("@with_render_diff expected a render diff pair, a list of pairs, or registered pairs")


def _run_pair(pair, defaults):
    options = dict(defaults)
    options.update({key: value for key, value in pair.items() if key not in ("expected", "actual")})
    return assert_render_diff(pair["expected"], pair["actual"], **options)


def with_render_diff(func=None, **defaults):
    """Decorate a unittest method and require at least one PDF render diff.

    The test can either call `self.add_render_diff(expected, actual, **opts)` or
    return a pair such as `(expected, actual)` / `{"expected": ..., "actual": ...}`.
    """

    def decorate(test_func):
        @wraps(test_func)
        def wrapper(self, *args, **kwargs):
            pairs = []
            completed = []
            previous_add = getattr(self, "add_render_diff", None)
            previous_assert = getattr(self, "assertRenderDiff", None)

            def add_render_diff(expected, actual, **options):
                pairs.append(render_diff_pair(expected, actual, **options))

            def assert_render_diff_now(expected, actual, **options):
                result = _run_pair(render_diff_pair(expected, actual, **options), defaults)
                completed.append(result)
                return result

            self.add_render_diff = add_render_diff
            self.assertRenderDiff = assert_render_diff_now
            try:
                result = test_func(self, *args, **kwargs)
                pairs.extend(_pairs_from_result(result))
                if not pairs and not completed:
                    raise AssertionError("@with_render_diff test did not register or return any PDF pairs")
                for pair in pairs:
                    completed.append(_run_pair(pair, defaults))
            finally:
                if previous_add is None:
                    delattr(self, "add_render_diff")
                else:
                    self.add_render_diff = previous_add
                if previous_assert is None:
                    delattr(self, "assertRenderDiff")
                else:
                    self.assertRenderDiff = previous_assert

        return wrapper

    if func is not None:
        return decorate(func)
    return decorate
