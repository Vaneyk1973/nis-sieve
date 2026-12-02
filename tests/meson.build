arc_test = executable('test-arc', 'test_arc.cpp', dependencies: cache_headers)
test('arc', arc_test, suite: 'unit')

python = import('python').find_installation()
check_kt2 = files('check_kt2.py')
check_large_kt2 = files('check_large_kt2.py')
if get_option('reference_tests')
  cachesim = find_program('cachesim')
endif

foreach policy : ['lru', 'sieve', 'arc']
  replay_args = ['--simulator', simulator, '--policy', policy]
  test('kt2-' + policy, python, args: check_kt2 + replay_args, suite: 'kt2')

  if get_option('reference_tests')
    test(
      'kt2-reference-' + policy,
      python,
      args: check_kt2 + replay_args + [
        '--cachesim', cachesim.full_path(),
        '--output', meson.current_build_dir() / 'kt2-results' / policy,
      ],
      suite: 'kt2-reference',
    )
  endif

  if get_option('large_trace_tests')
    test(
      'kt2-large-' + policy,
      python,
      args: check_large_kt2 + replay_args + [
        '--output', meson.current_build_dir() / 'kt2-large-results' / policy,
      ],
      suite: 'kt2-large',
      is_parallel: false,
      timeout: 3600,
    )
  endif
endforeach

run_target(
  'check-environment',
  command: [python] + files('check_environment.py') + [
    '--meson-version', meson.version(),
    '--prototype-test', prototype_arc_test,
    '--prototype-replay', prototype_arc_replay,
  ],
)
