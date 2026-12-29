import os
import sys
import sysconfig
from setuptools import setup

import pybind11
from pybind11.setup_helpers import ParallelCompile, Pybind11Extension, build_ext

__version__ = '0.1.0'

with open('README.md', encoding='utf-8') as readme:
    long_description = readme.read()

# Compile the source files in parallel, unless PYSFML11_BUILD_JOBS says otherwise
ParallelCompile('PYSFML11_BUILD_JOBS', default=0).install()

# SFML 3 uses std::filesystem::path, which needs macOS 10.15, while pybind11 targets 10.14 by
# default. The target can't be lower than the one Python was built for.
if sys.platform == 'darwin' and 'MACOSX_DEPLOYMENT_TARGET' not in os.environ:
    python_target = str(sysconfig.get_config_var('MACOSX_DEPLOYMENT_TARGET') or '10.15')
    os.environ['MACOSX_DEPLOYMENT_TARGET'] = max(
        '10.15', python_target, key=lambda v: [int(x) for x in v.split('.')])

include_dirs = [pybind11.get_include(False), pybind11.get_include(True)]
library_dirs = []

# Where SFML is installed, for the builds that don't use conda. The wheels are built with it
sfml_prefix = os.getenv('PYSFML11_SFML_PREFIX')
conda_prefix = os.getenv(
    'CONDA_PREFIX', os.getenv('MINICONDAPATH', os.getenv('CONDA')))
license_files = ['LICENSE']
if sfml_prefix:
    # The wheels bundle SFML and its dependencies, so they need their licenses too
    license_files += ['licenses/*']
    if sys.platform.startswith('linux'):
        license_files += ['licenses/linux/*']
    sfml_prefix = os.path.abspath(sfml_prefix)
    include_dirs.append(os.path.join(sfml_prefix, 'include'))
    library_dirs.append(os.path.join(sfml_prefix, 'lib'))
elif conda_prefix:
    if sys.platform.startswith('win'):
        include_dirs.append(os.path.join(conda_prefix, 'Library', 'include'))
        library_dirs.append(os.path.join(conda_prefix, 'Library', 'lib'))
    else:
        include_dirs.append(os.path.join(conda_prefix, 'include'))
        library_dirs.append(os.path.join(conda_prefix, 'lib'))
else:
    include_dirs.append('/usr/local/include')
    library_dirs.append('/usr/local/lib')

ext_modules = [
    Pybind11Extension(
        "pysfml11",
        [
            'src/main.cpp', 'src/system.cpp', 'src/window.cpp',
            'src/graphics.cpp', 'src/audio.cpp', 'src/network.cpp'
        ],
        depends=['src/pysfml11.hpp'],
        cxx_std=17,
        define_macros=[('VERSION_INFO', __version__)],
        include_dirs=include_dirs,
        library_dirs=library_dirs,
        libraries=[
            'sfml-network', 'sfml-audio', 'sfml-graphics',
            'sfml-window', 'sfml-system'
        ],
        language='c++'
    ),
]

setup(
    name="pysfml11",
    version=__version__,
    author='Martin Renou',
    author_email='martin.renou@gmail.com',
    url='https://github.com/martinRenou/pysfml11',
    description='Python binding for the SFML library, using pybind11',
    long_description=long_description,
    long_description_content_type='text/markdown',
    license_files=license_files,
    python_requires='>=3.9',
    ext_modules=ext_modules,
    extras_require={
        "test": ["pytest", "numpy"],
        "examples": ["numpy"],
    },
    cmdclass={'build_ext': build_ext},
    zip_safe=False,
)
