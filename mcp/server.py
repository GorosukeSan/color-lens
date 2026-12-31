"""Color Lens MCP server: JSON-RPC 2.0 over standard input and output, with the Python standard library only.

Every tool runs ColorLensCli.exe and returns its JSON answer; the tools that make a picture also return the picture.
"""
import base64
import json
import os
import pathlib
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
VERSION = (ROOT / "VERSION").read_text(encoding="utf-8").strip()
PROTOCOL_VERSIONS = ("2025-11-25", "2025-06-18", "2025-03-26", "2024-11-05")
LARGEST_INLINE_PICTURE = 4 * 1024 * 1024  # bytes

INSTRUCTIONS = (
    "Color vision deficiency checks. make_comparison_sheet and snapshot_window return one PNG with the original and each "
    "type of color vision side by side. start_lens puts a live filter on the user's screen: use it only when asked, and "
    "call stop_lens when done unless the user wants to keep it.")

# --- tool definitions ---------------------------------------------------------------------------------------------


def text(description):
    return {"type": "string", "description": description}


def flag(description):
    return {"type": "boolean", "description": description}


def integer(description, minimum, maximum):
    return {"type": "integer", "description": description, "minimum": minimum, "maximum": maximum}


def choice(description, *values):
    return {"type": "string", "description": description, "enum": list(values)}


TARGET = {
    "hwnd": text('Window handle from list_windows, such as "0x1A2B3C". The most precise choice.'),
    "title": text("Part of the window title, in any case."),
    "process": text('Part of the program name, in any case, such as "notepad".'),
}
SEVERITY = integer("Severity in percent. 100 (default) is dichromacy, less is anomalous trichromacy. Not used for achroma.",
                   0, 100)
FILTER = choice("Type of color vision.", "protan", "deutan", "tritan", "achroma", "none")
MODE = choice("simulate shows what is seen; correct shifts colors so that they are easier to tell apart, which is "
              "possible with protan, deutan and tritan only.",
              "simulate", "correct")
COMPARE = flag("Keep the left half unfiltered, with a line between the halves. Not with the whole screen.")
RETURN_IMAGE = flag("Return the PNG itself too. Default true.")
SHEET = {
    "severity": SEVERITY,
    "include_correction": flag("Add tiles with the corrected colors, under the simulations."),
    "correction_only": flag("Show the original and the corrected tiles only."),
    "columns": integer("Tiles per row. Default 3, or 5 with corrections.", 1, 8),
    "tile_width": integer("Width of a tile in pixels. Default: the width of the picture, 640 at most.", 32, 4096),
    "labels": flag("Write the type of color vision above each tile. Default true."),
    "return_image": RETURN_IMAGE,
}

# name: (description, properties, required)
TOOLS = {
    "list_windows": (
        "List the visible windows (hwnd, pid, process, title, size) to find a target for snapshot_window or start_lens.",
        {"filter": text("Only windows with this text in the title or the program name.")}, []),
    "make_comparison_sheet": (
        "Make one PNG that shows an image as seen with each type of color vision: original, protan (red-weak), deutan "
        "(green-weak), tritan (blue-weak) and achromatopsia (luminance only), and on request with corrected colors. "
        "For checking whether a UI, a chart or an illustration still works for people with color vision deficiency. "
        "Writes <image name>.cvd.png beside the image unless output is given.",
        {"image": text("Path of a PNG, JPEG, BMP, GIF, TIFF or WebP file."), "output": text("Path of the PNG to write."),
         **SHEET}, ["image"]),
    "snapshot_window": (
        "Capture one window, without anything that covers it, and make a comparison sheet of it. The files go to "
        "Pictures\\ColorLensOpen unless output is given. A window has to match all of hwnd, title and process that are "
        "given. Minimized windows cannot be captured.",
        {**TARGET, "output": text("Path of the PNG to write."), "save_original": flag("Also save the unfiltered capture."),
         **SHEET}, []),
    "filter_image": (
        "Write one filtered copy of an image in full size.",
        {"image": text("Path of the image file."), "filter": FILTER, "severity": SEVERITY, "mode": MODE,
         "output": text("Path of the PNG to write. Default: <image name>.<filter>[.correct].png"),
         "return_image": RETURN_IMAGE}, ["image", "filter"]),
    "start_lens": (
        "Put a live filter on the user's screen: over one window, which it follows and which stays usable, or over the "
        "whole screen. Starts the Color Lens GUI minimized when it is not running. The filter stays until stop_lens. "
        "Give hwnd, title or process for a window, or screen=true. Values that are not given stay as the GUI has them; "
        "values that are given are saved as its new settings.",
        {**TARGET, "screen": flag("The whole screen. An approximation; a window is filtered exactly."), "filter": FILTER,
         "severity": SEVERITY, "mode": MODE, "compare": COMPARE}, []),
    "set_lens": (
        "Change the filter of the running Color Lens GUI without changing its target. The values are saved as its new "
        "settings.",
        {"filter": FILTER, "severity": SEVERITY, "mode": MODE, "compare": COMPARE}, []),
    "stop_lens": ("Turn the live filter off. The GUI stays open.", {}, []),
    "lens_status": ("Tell whether the Color Lens GUI is running and what it filters.", {}, []),
    "quit_gui": ("Close the Color Lens GUI, which also turns the filter off.", {}, []),
}


# A filter that an older version has started must be possible to find and to turn off.
FOR_ANY_VERSION = {"stop_lens", "lens_status", "quit_gui"}


def tool_list():
    return [{"name": name, "description": description,
             "inputSchema": {"type": "object", "properties": properties, "required": required,
                             "additionalProperties": False}}
            for name, (description, properties, required) in TOOLS.items()]


# --- running the command line -------------------------------------------------------------------------------------


def find_program():
    """COLOR_LENS_EXE first, then the bin folder of the plugin, then the one that scripts/setup.ps1 fills."""
    if os.environ.get("COLOR_LENS_EXE"):
        return pathlib.Path(os.environ["COLOR_LENS_EXE"])
    folders = [ROOT / "bin"]
    if os.environ.get("CLAUDE_PLUGIN_DATA"):
        folders.append(pathlib.Path(os.environ["CLAUDE_PLUGIN_DATA"]) / "bin")
    return next((folder / "ColorLensCli.exe" for folder in folders if (folder / "ColorLensCli.exe").is_file()), None)


def run_program(program, arguments):
    done = subprocess.run([str(program), *arguments], stdin=subprocess.DEVNULL, capture_output=True, timeout=120,
                          creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))
    output = done.stdout.decode("utf-8", "replace").strip()
    try:
        return json.loads(output)
    except ValueError:
        return {"ok": False, "error": f"unexpected output, exit code {done.returncode}: {output[-500:]}"}


checked_programs = set()  # those whose version is known to fit, by path and time of change


def program_problem(program, any_version):
    """None, or what is wrong. A plugin update brings new scripts, but leaves the programs in the data folder as they are."""
    if program is None or not program.is_file():
        return ("ColorLensCli.exe was not found. Get it with scripts/setup.ps1, build it with build.bat, or set "
                "COLOR_LENS_EXE to its path.")
    if any_version:
        return None
    identity = (str(program), program.stat().st_mtime_ns)
    if identity not in checked_programs:
        found = run_program(program, ["--version"]).get("version", "unknown")
        if found != VERSION:
            return (f"{program} is version {found}, but this plugin is version {VERSION}. Close Color Lens, then get the "
                    "matching programs with scripts/setup.ps1.")
        checked_programs.add(identity)
    return None


def run_cli(arguments, any_version=False):
    program = find_program()
    problem = program_problem(program, any_version)
    return {"ok": False, "error": problem} if problem else run_program(program, arguments)


def with_values(given, *names):
    """--name value for every argument that was given; the options are spelt with "-" instead of "_"."""
    options = []
    for name in names:
        if given.get(name) not in (None, ""):
            options += ["--" + name.replace("_", "-"), str(given[name])]
    return options


def with_mode(given):
    return ["--" + given["mode"]] if given.get("mode") else []


def with_sheet(given):
    options = with_values(given, "severity", "columns", "tile_width")
    if given.get("correction_only"):
        options.append("--correct-only")
    elif given.get("include_correction"):
        options.append("--correct")
    if given.get("labels") is False:
        options.append("--no-labels")
    return options + with_output(given)


def with_output(given):
    return ["--out", given["output"]] if given.get("output") else []


def with_lens(given):
    options = with_values(given, "filter", "severity") + with_mode(given)
    if given.get("compare") is not None:
        options.append("--compare" if given["compare"] else "--no-compare")
    return options


def command_line(name, given):
    target = with_values(given, "hwnd", "title", "process")
    if name == "list_windows":
        return ["windows", *with_values(given, "filter")]
    if name == "make_comparison_sheet":
        return ["sheet", given["image"], *with_sheet(given)]
    if name == "snapshot_window":
        return ["snapshot", *target, *with_sheet(given), *(["--save-original", "1"] if given.get("save_original") else [])]
    if name == "filter_image":
        correct = ["--correct"] if given.get("mode") == "correct" else []
        return ["filter", given["image"], *with_values(given, "filter", "severity"), *correct, *with_output(given)]
    if name == "start_lens":
        return ["lens", *target, *(["--screen"] if given.get("screen") else []), *with_lens(given)]
    if name == "set_lens":
        return ["lens-set", *with_lens(given)]
    return {"stop_lens": ["lens-stop"], "lens_status": ["status"], "quit_gui": ["quit"]}[name]


def picture(path):
    data = base64.b64encode(pathlib.Path(path).read_bytes()).decode("ascii")
    return [{"type": "image", "data": data, "mimeType": "image/png"}]


def value_problem(name, value, schema):
    """None, or how the value differs from its schema."""
    kind = schema["type"]
    if not isinstance(value, {"string": str, "boolean": bool, "integer": int}[kind]) or (
            kind == "integer" and isinstance(value, bool)):
        return f"{name} must be {'an' if kind == 'integer' else 'a'} {kind}"
    if "enum" in schema and value not in schema["enum"]:
        return f"{name} must be one of: " + ", ".join(schema["enum"])
    if kind == "integer" and not schema["minimum"] <= value <= schema["maximum"]:
        return f"{name} must be from {schema['minimum']} to {schema['maximum']}"
    return None


def check_arguments(name, given):
    """The arguments with whole numbers as int and without nulls, and a list of what is wrong with them."""
    _, properties, required = TOOLS[name]
    given = {key: int(value) if isinstance(value, float) and value.is_integer() else value
             for key, value in given.items() if value is not None}
    problems = [f"unknown argument: {key}" for key in given if key not in properties]
    problems += [problem for key, value in given.items()
                 if key in properties and (problem := value_problem(key, value, properties[key]))]
    problems += [f"missing: {key}" for key in required if given.get(key) in (None, "")]
    return given, problems


def call_tool(name, given):
    if name not in TOOLS:
        return result({"ok": False, "error": f"unknown tool: {name}"})
    given, problems = check_arguments(name, given)
    if problems:
        return result({"ok": False, "error": "; ".join(problems)})
    answer = run_cli(command_line(name, given), any_version=name in FOR_ANY_VERSION)
    if not (answer.get("ok") and answer.get("output") and given.get("return_image", True)):
        return result(answer)
    size = os.path.getsize(answer["output"])
    if size > LARGEST_INLINE_PICTURE:
        advice = " or ask for a smaller tile_width" if "tile_width" in TOOLS[name][1] else ""
        answer["image_not_returned"] = (f"The PNG has {size / 2**20:.1f} MiB, more than the {LARGEST_INLINE_PICTURE >> 20} MiB "
                                        f"that are sent along. Open the output file{advice}.")
        return result(answer)
    return result(answer, picture(answer["output"]))


def result(answer, more=()):
    return {"content": [{"type": "text", "text": json.dumps(answer, ensure_ascii=False)}, *more], "isError": not answer.get("ok")}


# --- the protocol -------------------------------------------------------------------------------------------------


class InvalidParams(Exception):
    pass


def initialize(params):
    wanted = params.get("protocolVersion")
    return {"protocolVersion": wanted if wanted in PROTOCOL_VERSIONS else PROTOCOL_VERSIONS[0],
            "capabilities": {"tools": {}}, "serverInfo": {"name": "color-lens", "version": VERSION},
            "instructions": INSTRUCTIONS}


def run_tool(params):
    name, given = params.get("name"), params.get("arguments")
    if not isinstance(name, str) or not isinstance(given, (dict, type(None))):
        raise InvalidParams("name must be a string and arguments an object")
    try:
        return call_tool(name, given or {})
    except Exception as error:  # whatever one call does, the server has to stay for the next one
        return result({"ok": False, "error": f"{type(error).__name__}: {error}"})


METHODS = {
    "initialize": initialize,
    "ping": lambda params: {},
    "tools/list": lambda params: {"tools": tool_list()},
    "tools/call": run_tool,
}


def respond(message):
    """The answer to one message, or None for a notification."""
    if "id" not in message or "method" not in message:
        return None
    answer = {"jsonrpc": "2.0", "id": message["id"]}
    name, params = message["method"], message.get("params")
    if not isinstance(name, str) or name not in METHODS:
        return {**answer, "error": {"code": -32601, "message": f"method not found: {name}"}}
    try:
        if not isinstance(params, (dict, type(None))):
            raise InvalidParams("params must be an object")
        return {**answer, "result": METHODS[name](params or {})}
    except InvalidParams as error:
        return {**answer, "error": {"code": -32602, "message": str(error)}}


def main():
    for line in sys.stdin.buffer:
        try:
            message = json.loads(line)
        except (ValueError, RecursionError):
            if not line.strip():
                continue
            answer = {"jsonrpc": "2.0", "id": None, "error": {"code": -32700, "message": "not JSON"}}
        else:
            answer = respond(message) if isinstance(message, dict) else None
        if answer is not None:
            sys.stdout.buffer.write(json.dumps(answer).encode("ascii") + b"\n")  # ASCII: a lone surrogate has no UTF-8
            sys.stdout.buffer.flush()


if __name__ == "__main__":
    main()
