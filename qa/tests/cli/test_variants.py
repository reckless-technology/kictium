#
# This program source code file is part of Kictium, a free EDA CAD application derived from KiCad.
#
# Copyright Reckless Technology.
#
# This program is free software: you can redistribute it and/or modify it under the terms of the GNU General Public
# License as published by the Free Software Foundation, version 3 of the License.
#
# This program is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied
# warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU General Public License for more
# details.
#
# You should have received a copy of the GNU General Public License along with this program.  If not, see
# <https://www.gnu.org/licenses/>.
#
# SPDX-License-Identifier: GPL-3.0-only
#

"""A job which names a variant the design does not have writes nothing and says so."""

import json
import shutil
from pathlib import Path

import pytest

import utils

DATA = Path(__file__).resolve().parent.parent.parent / "data"

# A schematic and a board which both have Variant1 and Variant2
BOTH = (DATA / "pcb" / "issue24900", "TestProject", "Variant1")

# A schematic with 'Variant 1' and 'Variant2' whose board was never updated from it, so has no variant
SCHEMATIC_ONLY = (DATA / "sch" / "variants", "variants", "Variant 1")

UNKNOWN = "NoSuchVariant"

# The name the editors show for the base design
DEFAULT = "< Default >"

PLOT = ["--mode-single", "--layers", "F.Cu"]

# name: (command, output name)
BOARD_JOBS = {
    "step": (["pcb", "export", "step"], "out.step"),
    "vrml": (["pcb", "export", "vrml"], "out.wrl"),
    "dxf": (["pcb", "export", "dxf", *PLOT], "out.dxf"),
    "pdf": (["pcb", "export", "pdf", *PLOT], "out.pdf"),
    "png": (["pcb", "export", "png", "--layers", "F.Cu"], "out.png"),
    "ps": (["pcb", "export", "ps", *PLOT], "out.ps"),
    "svg": (["pcb", "export", "svg", *PLOT], "out.svg"),
    "gerbers": (["pcb", "export", "gerbers", "--layers", "F.Cu"], "out/"),
    "pos": (["pcb", "export", "pos"], "out.pos"),
    "ipc2581": (["pcb", "export", "ipc2581"], "out.xml"),
    "odb": (["pcb", "export", "odb"], "out.zip"),
    "bom": (["pcb", "export", "bom"], "out.csv"),
    "drc": (["pcb", "drc"], "out.rpt"),
    "render": (["pcb", "render", "--width", "64", "--height", "64"], "out.png"),
    "downgrade": (["pcb", "downgrade", "--target", "9.0", "--force"], "out.kicad_pcb"),
}

SCHEMATIC_JOBS = {
    "netlist": (["sch", "export", "netlist", "--format", "kicadxml"], "out.xml"),
    "bom": (["sch", "export", "bom"], "out.csv"),
    "pdf": (["sch", "export", "pdf"], "out.pdf"),
    "svg": (["sch", "export", "svg"], "out/"),
    "dxf": (["sch", "export", "dxf"], "out/"),
    "ps": (["sch", "export", "ps"], "out/"),
    "png": (["sch", "export", "png"], "out/"),
    "downgrade": (["sch", "downgrade", "--target", "9.0", "--force"], "out.kicad_sch"),
}


def _run(tmp_path, design, command, output_name, extension, variants):
    source, project, _ = design
    work = tmp_path / "project"

    if not work.exists():
        shutil.copytree(source, work)

    output = tmp_path / "output"
    shutil.rmtree(output, ignore_errors=True)
    output.mkdir()

    arguments = [utils.kicad_cli(), *command]

    for variant in variants:
        arguments += ["--variant", variant]

    arguments += ["-o", str(output / output_name) + ("/" if output_name.endswith("/") else ""),
                  str(work / (project + extension))]
    stdout, stderr, exitcode = utils.run_and_capture(arguments)
    return stdout + stderr, exitcode, [path for path in output.rglob("*") if path.is_file()]


def _assert_refused(result, owner, variant=UNKNOWN):
    text, exitcode, written = result
    assert exitcode > 0, text
    assert f"The {owner} has no variant named '{variant}'." in text, text
    assert not written, written


@pytest.mark.parametrize("name", BOARD_JOBS)
def test_board_job_refuses_unknown_variant(tmp_path, name):
    command, output = BOARD_JOBS[name]
    result = _run(tmp_path, BOTH, command, output, ".kicad_pcb", [UNKNOWN])
    _assert_refused(result, "board")
    assert "'Variant1', 'Variant2'" in result[0], result[0]


@pytest.mark.parametrize("name", BOARD_JOBS)
def test_board_job_writes_known_variant(tmp_path, name):
    command, output = BOARD_JOBS[name]
    text, exitcode, written = _run(tmp_path, BOTH, command, output, ".kicad_pcb", ["Variant1"])
    assert exitcode == 0 and written, text


@pytest.mark.parametrize("name", BOARD_JOBS)
def test_board_job_asks_for_an_update_from_the_schematic(tmp_path, name):
    command, output = BOARD_JOBS[name]
    result = _run(tmp_path, SCHEMATIC_ONLY, command, output, ".kicad_pcb", ["Variant 1"])
    _assert_refused(result, "board", "Variant 1")
    assert "update the board from the schematic" in result[0], result[0]


# downgrade takes one --variant
@pytest.mark.parametrize("name", [name for name in BOARD_JOBS if name != "downgrade"])
def test_board_job_refuses_unknown_second_variant(tmp_path, name):
    command, output = BOARD_JOBS[name]
    stem, dot, suffix = output.partition(".")
    output = stem.rstrip("/") + "-${VARIANT}" + dot + suffix + ("/" if output.endswith("/") else "")
    _assert_refused(_run(tmp_path, BOTH, command, output, ".kicad_pcb", ["Variant1", UNKNOWN]), "board")


@pytest.mark.parametrize("name", SCHEMATIC_JOBS)
def test_schematic_job_refuses_unknown_variant(tmp_path, name):
    command, output = SCHEMATIC_JOBS[name]
    result = _run(tmp_path, SCHEMATIC_ONLY, command, output, ".kicad_sch", [UNKNOWN])
    _assert_refused(result, "schematic")
    assert "'Variant 1', 'Variant2'" in result[0], result[0]


@pytest.mark.parametrize("name", [name for name in SCHEMATIC_JOBS if name != "downgrade"])
def test_schematic_job_refuses_unknown_second_variant(tmp_path, name):
    command, output = SCHEMATIC_JOBS[name]
    stem, dot, suffix = output.partition(".")
    output = stem.rstrip("/") + "-${VARIANT}" + dot + suffix + ("/" if output.endswith("/") else "")
    _assert_refused(_run(tmp_path, SCHEMATIC_ONLY, command, output, ".kicad_sch", ["Variant 1", UNKNOWN]),
                    "schematic")


def test_schematic_variant_name_in_another_case(tmp_path):
    command, output = SCHEMATIC_JOBS["bom"]
    rows = []

    for variant in ("Variant 1", "VARIANT 1", DEFAULT):
        text, exitcode, written = _run(tmp_path, SCHEMATIC_ONLY, command, output, ".kicad_sch", [variant])
        assert exitcode == 0 and written, text
        rows.append(written[0].read_text(encoding="utf-8"))

    assert rows[1] == rows[0]
    assert rows[2] != rows[0]


def test_project_downgrade_refuses_a_board_without_the_variant(tmp_path):
    source, project, variant = SCHEMATIC_ONLY
    work = tmp_path / "project"
    shutil.copytree(source, work)
    output = tmp_path / "output"
    stdout, stderr, exitcode = utils.run_and_capture(
        [utils.kicad_cli(), "project", "downgrade", "--target", "9.0", "--force", "--variant", variant,
         "--output", str(output), str(work / (project + ".kicad_pro"))])
    assert exitcode > 0, stdout + stderr
    assert "update the board from the schematic" in stdout + stderr, stdout + stderr
    assert not output.exists(), list(output.rglob("*"))


def test_jobset_jobs_refuse_unknown_variant(tmp_path):
    source, project, _ = BOTH
    work = tmp_path / "project"
    shutil.copytree(source, work)

    # job type: the settings which name the variant
    one = {"variant": UNKNOWN}
    several = {"variant_names": [UNKNOWN]}
    jobs = {
        "pcb_export_3d": one,
        "pcb_render": {"variant": UNKNOWN, "width": 64, "height": 64},
        "pcb_export_dxf": one,
        "pcb_export_pdf": one,
        "pcb_export_png": one,
        "pcb_export_ps": one,
        "pcb_export_svg": one,
        "pcb_export_gerbers": one,
        "pcb_export_pos": one,
        "pcb_export_ipc2581": several,
        "pcb_export_odb": several,
        "pcb_export_bom": several,
        "pcb_drc": one,
        "sch_export_netlist": several,
        "sch_export_bom": several,
        "sch_export_plot_pdf": {"variant_name": UNKNOWN},
        "sch_export_plot_svg": several,
        "sch_export_plot_dxf": several,
        "sch_export_plot_ps": several,
        "sch_export_plot_png": several,
    }
    jobset = {
        "meta": {"version": 1},
        "jobs": [{"id": f"00000000-0000-0000-0000-{number:012d}", "type": job, "description": job,
                  "settings": settings}
                 for number, (job, settings) in enumerate(jobs.items(), 1)],
        "outputs": [{"id": "00000000-0000-0000-0001-000000000000", "type": "folder",
                     "settings": {"output_path": "output/"}}],
    }
    jobset_file = work / "variants.kicad_jobset"
    jobset_file.write_text(json.dumps(jobset), encoding="utf-8")

    stdout, stderr, exitcode = utils.run_and_capture(
        [utils.kicad_cli(), "jobset", "run", "--file", str(jobset_file), str(work / (project + ".kicad_pro"))],
        cwd=work)
    text = stdout + stderr
    assert exitcode > 0, text
    assert text.count(f"has no variant named '{UNKNOWN}'") == len(jobs), text
    written = [path for path in (work / "output").rglob("*") if path.is_file()]
    assert not written, written


SEVERAL = "This export writes one variant a run"

# The commands which write a file for each variant, or put them all in one package
WRITE_EVERY_VARIANT = {"bom", "render", "odb"}


def _assert_refused_several(result):
    text, exitcode, written = result
    assert exitcode > 0, text
    assert SEVERAL in text, text
    assert not written, written


def _token_name(output):
    stem, dot, suffix = output.partition(".")
    return stem.rstrip("/") + "-${VARIANT}" + dot + suffix + ("/" if output.endswith("/") else "")


@pytest.mark.parametrize("name", [name for name in BOARD_JOBS if name not in WRITE_EVERY_VARIANT | {"downgrade"}])
def test_board_job_refuses_several_variants(tmp_path, name):
    command, output = BOARD_JOBS[name]

    for output_name in (output, _token_name(output)):
        _assert_refused_several(_run(tmp_path, BOTH, command, output_name, ".kicad_pcb", ["Variant1", "Variant2"]))


@pytest.mark.parametrize("name", [name for name in SCHEMATIC_JOBS if name not in ("bom", "downgrade")])
def test_schematic_job_refuses_several_variants(tmp_path, name):
    command, output = SCHEMATIC_JOBS[name]

    for output_name in (output, _token_name(output)):
        _assert_refused_several(_run(tmp_path, SCHEMATIC_ONLY, command, output_name, ".kicad_sch",
                                     ["Variant 1", "Variant2"]))


def test_one_variant_named_twice(tmp_path):
    command, output = SCHEMATIC_JOBS["netlist"]
    text, exitcode, written = _run(tmp_path, SCHEMATIC_ONLY, command, output, ".kicad_sch",
                                   ["Variant 1", "VARIANT 1"])
    assert exitcode == 0 and written, text


@pytest.mark.parametrize("design, jobs, extension, variants", [
    (BOTH, BOARD_JOBS, ".kicad_pcb", ["Variant1", "Variant2"]),
    (SCHEMATIC_ONLY, SCHEMATIC_JOBS, ".kicad_sch", ["Variant 1", "Variant2"]),
])
def test_parts_list_for_each_variant(tmp_path, design, jobs, extension, variants):
    command, output = jobs["bom"]
    text, exitcode, written = _run(tmp_path, design, command, _token_name(output), extension, variants)
    assert exitcode == 0 and len(written) == 2, text


@pytest.mark.parametrize("design, command, extension, variants", [
    (BOTH, ["pcb", "export", "bom"], ".kicad_pcb", ["Variant1", "Variant2"]),
    (SCHEMATIC_ONLY, ["sch", "export", "bom"], ".kicad_sch", ["Variant 1", "Variant2"]),
])
def test_parts_list_without_an_output_name_refuses_several_variants(tmp_path, design, command, extension, variants):
    source, project, _ = design
    work = tmp_path / "project"
    shutil.copytree(source, work)
    before = set(work.rglob("*"))

    arguments = [utils.kicad_cli(), *command]

    for variant in variants:
        arguments += ["--variant", variant]

    stdout, stderr, exitcode = utils.run_and_capture(arguments + [str(work / (project + extension))], cwd=work)
    assert exitcode > 0 and SEVERAL in stdout + stderr, stdout + stderr
    assert not {path for path in set(work.rglob("*")) - before if path.suffix == ".csv"}


def test_render_writes_each_variant(tmp_path):
    command, output = BOARD_JOBS["render"]
    text, exitcode, written = _run(tmp_path, BOTH, command, _token_name(output), ".kicad_pcb",
                                   ["Variant1", "Variant2"])
    assert exitcode == 0 and len(written) == 2, text


def test_jobset_jobs_refuse_several_variants(tmp_path):
    source, project, _ = BOTH
    work = tmp_path / "project"
    shutil.copytree(source, work)

    names = {"variant_names": ["Variant1", "Variant2"]}
    jobs = ["pcb_export_ipc2581", "pcb_export_bom", "sch_export_netlist", "sch_export_bom", "sch_export_plot_pdf",
            "sch_export_plot_svg", "sch_export_plot_dxf", "sch_export_plot_ps", "sch_export_plot_png"]
    jobset = {
        "meta": {"version": 1},
        "jobs": [{"id": f"00000000-0000-0000-0000-{number:012d}", "type": job, "description": job, "settings": names}
                 for number, job in enumerate(jobs, 1)],
        "outputs": [{"id": "00000000-0000-0000-0001-000000000000", "type": "folder",
                     "settings": {"output_path": "output/"}}],
    }
    jobset_file = work / "several.kicad_jobset"
    jobset_file.write_text(json.dumps(jobset), encoding="utf-8")

    stdout, stderr, exitcode = utils.run_and_capture(
        [utils.kicad_cli(), "jobset", "run", "--file", str(jobset_file), str(work / (project + ".kicad_pro"))],
        cwd=work)
    text = stdout + stderr
    assert exitcode > 0, text
    assert text.count(SEVERAL) == len(jobs), text
    written = [path for path in (work / "output").rglob("*") if path.is_file()]
    assert not written, written
