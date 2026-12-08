src_files = files('compile.cpp', 'display.cpp', 'judge.cpp', 'parseConfig.cpp')
if host_machine.system() == 'windows'
    windows = import('windows')
    src_files += windows.compile_resources('win/resource.rc', depend_files: 'win/app.manifest')
endif
