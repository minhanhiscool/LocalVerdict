project(
    'localverdict',
    'cpp',
    'c',
    version: '0.1.0',
    meson_version: '>=1.10.0',
    license: 'MIT',
    default_options: [
        'cpp_std=c++23,c++latest',
        'warning_level=3',
        'buildtype=debugoptimized',
        'b_lto=true',
        'b_colorout=always',
    ],
)

cmake = import('cmake')

opts = cmake.subproject_options()
opts.add_cmake_defines(
    {
        'REPROC++': true,
    },
)

reproc_proj = cmake.subproject('reproc', options: opts)
reproc_dep = reproc_proj.dependency('reproc++')

spinnercpp = subproject('spinnercpp')
spinnercpp_dep = spinnercpp.get_variable('spinnercpp_dep')

json = dependency('nlohmann_json', required: true)

if get_option('tests') == true
    catch2 = dependency('catch2-with-main', required: true)
endif

subdir('src')
subdir('tests')

sanitize_opts = []
if get_option('buildtype') == 'debugoptimized'
    if host_machine.system() == 'linux'
        sanitize_opts = ['b_sanitize=address,undefined,leak']
    elif host_machine.system() == 'darwin'
        sanitize_opts = ['b_sanitize=address,undefined']
    endif
endif

base_deps = [reproc_dep, json, spinnercpp_dep]
if host_machine.system() == 'windows'
    cpp = meson.get_compiler('cpp')

    base_deps += cpp.find_library('psapi', required: true)

    if cpp.get_id() == 'gcc'
        base_deps += cpp.find_library('stdc++exp', required: true)
    endif
endif

src_inc = include_directories('src')

grader_lib = static_library(
    'grader',
    sources: src_files,
    include_directories: src_inc,
    dependencies: base_deps,
    override_options: sanitize_opts,
)

exe_files = ['src/main.cpp']

if host_machine.system() == 'windows'
    windows = import('windows')
    exe_files += windows.compile_resources('src/win/resource.rc', depend_files: 'src/win/app.manifest')
endif

executable(
    'localverdict',
    exe_files,
    include_directories: src_inc,
    dependencies: base_deps,
    override_options: sanitize_opts,
    link_with: [grader_lib],
    build_subdir: 'bin',
)

if get_option('tests')
    grader_test = executable(
        'localverdict_test',
        sources: test_files,
        include_directories: src_inc,
        dependencies: base_deps + [catch2],
        override_options: sanitize_opts,
        link_with: [grader_lib],
        build_subdir: 'bin',
    )
    test('localverdict_test', grader_test)
endif
