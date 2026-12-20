#
# This program source code file is part of KiCad, a free EDA CAD application.
#
# Copyright (C) 2023 Mark Roszko <mark.roszko@gmail.com>
# Copyright (C) 2023 KiCad Developers
#
#  This program is free software; you can redistribute it and/or modify
#  it under the terms of the GNU General Public License as published by
#  the Free Software Foundation; either version 2 of the License, or
#  (at your option) any later version.
#
#  This program is distributed in the hope that it will be useful,
#  but WITHOUT ANY WARRANTY; without even the implied warranty of
#  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
#  GNU General Public License for more details.
#
#  You should have received a copy of the GNU General Public License
#  along with this program.  If not, see <https://www.gnu.org/licenses/>.
#

import atexit
import glob
import os
import shutil
import tempfile
from pathlib import Path

import pytest


def _isolate_user_locations() -> Path:
    """Point every user location kicad-cli can write at a temporary directory, so no test touches the real user
    settings, cache or documents. A variable the caller already set (the KICTIUM_ name counts as the KICAD_ one)
    is kept. The configuration home is chosen per command by utils.run_and_capture, which falls back to the
    "config" folder here. Runs when pytest loads this file, so every child process inherits it."""

    root = Path( tempfile.mkdtemp( prefix="kicad_qa_cli_" ) )
    atexit.register( shutil.rmtree, root, ignore_errors=True )

    for kicad_name, xdg_name, folder in ( ( 'KICAD_CACHE_HOME', 'XDG_CACHE_HOME', 'cache' ),
                                          ( 'KICAD_DOCUMENTS_HOME', None, 'documents' ),
                                          ( None, 'XDG_DATA_HOME', 'data' ),
                                          ( None, 'XDG_STATE_HOME', 'state' ),
                                          ( None, 'XDG_CONFIG_HOME', 'xdg-config' ) ):
        ( root / folder ).mkdir()

        if kicad_name and kicad_name not in os.environ and kicad_name.replace( 'KICAD_', 'KICTIUM_' ) not in os.environ:
            os.environ[kicad_name] = str( root / folder )

        if xdg_name and xdg_name not in os.environ:
            os.environ[xdg_name] = str( root / folder )

    ( root / 'config' ).mkdir()
    os.environ['KICAD_QA_SCRATCH_HOME'] = str( root )
    return root


_isolate_user_locations()

def pytest_report_header(config):
    """Print key environment vars."""
    path_val = os.environ.get("PATH", "")
    pythonpath_val = os.environ.get("PYTHONPATH", "")
    kibuildpaths_val = os.environ.get("KICAD_BUILD_PATHS", "")

    message = "Environment:\n"
    message += f"PATH={path_val}\n"
    message += f"PYTHONPATH={pythonpath_val}\n"
    message += f"KICAD_BUILD_PATHS={kibuildpaths_val}\n"

    return message


class KiTestFixture:
    junit: bool = False
    _output_path: Path = None
    _junit_folder: Path = None
    _ci_project_dir: Path = None
    _project_copy_root: Path = None
    _project_copies: dict = None

    # The board files kicad-cli opens as a project of their own when no project file sits beside them
    BARE_BOARD_SUFFIXES = ( '.kicad_pcb', '.brd' )

    def __init__( self, config, project_copy_root: Path = None ) -> None:
        self._junit = False
        self._project_copy_root = project_copy_root
        self._project_copies = {}

        env_project_dir = os.getenv( 'CI_PROJECT_DIR' )
        if env_project_dir is not None:
            self._ci_project_dir = Path( env_project_dir )

        junitxml = config.getoption("xmlpath")

        if junitxml is not None:
            p = Path( junitxml )
            p = Path( p.parent ) # get the directory as junitxml points to a file
            p = p.resolve() # get absolute path
            self._junit_folder = p
            self._junit = True
        else:
            p = Path.cwd()

        p = p.joinpath('output/')

        self._output_path = p

    def get_output_path( self, sub: str ) -> Path:
        """Return the calculated output path for test artifacts"""

        output_path =  self._output_path.joinpath( sub )

        os.makedirs( str( output_path ), exist_ok=True )

        return output_path

    def get_data_file_path( self, file: str ) -> Path:
        """Return the path of a file under qa/data. A file that belongs to a KiCad project (a .kicad_pro with its
        name sits beside it), or a board kicad-cli opens as one, is returned inside a copy private to this test:
        kicad-cli locks the project of a file it opens, even to export it, and parallel workers sharing one source
        project race on that lock file; and it writes the project's local settings beside it as it exits (#922)."""
        current_dir = os.path.dirname(__file__)
        base_data_path = os.path.abspath(os.path.join(current_dir, '../../data'))

        return self.copy_project_of( Path(base_data_path).joinpath(file) )

    def copy_project_of( self, path: Path ) -> Path:
        """Return where path is inside a copy, private to this test, of the project it belongs to, or path itself
        if it has none. A file has a project when a project file named like it sits beside it, or when it is a board
        with none, which kicad-cli opens as a new project and whose local settings (a .kicad_prl) it writes beside it
        (#914, #922). The copy is the whole directory when the project owns the directory, and only the files named
        like it when other projects share the directory (qa/data/pcb) or the board has no project file."""
        path = Path( path )

        if self._project_copy_root is None:
            return path

        has_project_file = ( path.parent / ( path.stem + '.kicad_pro' ) ).is_file()

        # Not a bare schematic: its sheets may be named otherwise, and a copy by name would leave them behind
        if not has_project_file and path.suffix.lower() not in self.BARE_BOARD_SUFFIXES:
            return path

        source_dir = path.parent
        is_dedicated_directory = has_project_file and len( list( source_dir.glob( '*.kicad_pro' ) ) ) == 1

        # A directory may hold a project that owns it and a bare board beside it: the two copies are kept apart
        copy_key = ( source_dir, is_dedicated_directory )

        if copy_key not in self._project_copies:
            copy_dir = self._project_copy_root / f'project-{len( self._project_copies )}-{source_dir.name}'

            if is_dedicated_directory:
                # Not a project lock: another test (qa_api opens qa/data/cli/basic_test in place) may hold one, which
                # can vanish while the directory is listed, and a copied lock would make the copy look locked (#857)
                shutil.copytree( source_dir, copy_dir, ignore=shutil.ignore_patterns( '~*.lck' ) )
            else:
                copy_dir.mkdir( parents=True )

            self._project_copies[copy_key] = copy_dir

        copy_dir = self._project_copies[copy_key]

        if not is_dedicated_directory:
            for sibling in source_dir.glob( glob.escape( path.stem ) + '.*' ):
                if sibling.is_file() and not ( copy_dir / sibling.name ).exists():
                    shutil.copy2( sibling, copy_dir / sibling.name )

        return copy_dir / path.name

    def add_attachment( self, path ) -> None:
        """Prints the attachment message line for junit reports"""

        if not self._junit:
            return

        # Coerce at the boundary so callers passing either Path or str both work.
        # Without this, str arguments crash on .relative_to() only when running
        # under GitLab CI (where self._junit is True and CI_PROJECT_DIR is set).
        attach_src_path = Path( path )

        # Make the attachment path relative, gitlab in particular wants it
        # relative to the CI_PROJECT_DIR variable
        if self._ci_project_dir is not None:
            attach_path = attach_src_path.relative_to( self._ci_project_dir )
        else:
            attach_path = attach_src_path.relative_to( self._junit_folder )

        print( "[[ATTACHMENT|{}]]".format( str( attach_path ) ) )


@pytest.fixture
def kitest( pytestconfig, tmp_path ):
    kitesthelper = KiTestFixture( pytestconfig, tmp_path / 'kitest-projects' )
    yield kitesthelper


# We need this on Windows when executing from ctest
if os.name == 'nt':
    for p in os.environ[ 'KICAD_BUILD_PATHS' ].split( ':' ):
        if os.path.isdir( p ):
            os.add_dll_directory( p )
