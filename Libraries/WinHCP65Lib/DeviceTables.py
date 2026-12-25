#!/usr/bin/env python3
"""Writes WinHCP65DeviceTables.h: the HCP65's keyboard and mouse as tables, from the descriptions the other platforms
read (CommonLibraries' InputLib/xml/Categories.xml and WinInputLib/xml), so that an HCP65 program reads no XML.

	python3 DeviceTables.py            writes the header beside this script
	python3 DeviceTables.py -check     fails if the header isn't what would be written

Run it again when those descriptions change.  TestWinHCP65's devices test compares what WinHCP65Devices.cpp makes of
the tables with what InputLib reads from the XML.
"""
import os
import sys
import xml.etree.ElementTree as ET

HERE = os.path.dirname(os.path.abspath(__file__))
LIBRARIES = os.path.normpath(os.path.join(HERE, "..", "..", "..", "CommonLibraries", "Libraries"))
XML = os.path.join(LIBRARIES, "WinInputLib", "xml")
OUTPUT = os.path.join(HERE, "WinHCP65DeviceTables.h")

KEYBOARD = "WinRAW Keyboard: Standard 104 Button Keyboard"
MOUSE = "WinRAW Mouse: Standard 5 Button Mouse"
DEVICE_FILES = ["WinRawStandardMouseAxes.xml", "WinRawStandardMouseButtons.xml", "WinRawStandardMouseWheels.xml",
				"WinRawStandardMouses.xml", "WinRawStd104ButtonKeyboard.xml"]
TYPES = {"UShort": "PT_uint16", "Short": "PT_int16", "UInt": "PT_uint32", "Int": "PT_int32"}
COMPARATORS = {"Equals": "ISCC_Equals", "LessThan": "ISCC_LessThan", "LessThanOrEquals": "ISCC_LessThanEquals",
			   "GreaterThan": "ISCC_GreaterThan", "GreaterThanOrEquals": "ISCC_GreaterThanEquals",
			   "NotEquals": "ISCC_NotEquals"}


def fail(message):
	sys.exit("DeviceTables.py: " + message)


def text(tag):
	return (tag.text or "").strip()


def quoted(string):
	if string is None:
		return "NULL"
	return '"' + string.replace("\\", "\\\\").replace('"', '\\"') + '"'


def read_devices():
	devices = {}
	for name in DEVICE_FILES:
		root = ET.parse(os.path.join(XML, name)).getroot()
		for device in root.iter("Device"):
			if device.find("ID") is not None:
				devices[text(device.find("ID"))] = device
	return devices


def read_formats():
	formats = {}
	for form in ET.parse(os.path.join(XML, "WindowsFormats.xml")).getroot().findall("Format"):
		channels = []
		for channel in form.findall("Channel"):
			if channel.get("Count") or channel.get("Type") not in TYPES:
				channels = None		#A format the tables don't hold: no device described here may use it.
				break
			channels.append((TYPES[channel.get("Type")], channel.get("Name")))
		formats[form.get("Name")] = channels
	return formats


def read_categories(names):
	categories = {}
	root = ET.parse(os.path.join(LIBRARIES, "InputLib", "xml", "Categories.xml")).getroot()
	for category in root.iter("Category"):
		name = text(category.find("Name"))
		if name in names:
			categories[name] = [text(generic) for generic in category.find("Generics").findall("Generic")]
	return categories


def read_value(tag, kind, channels):
	"""A <State> or <Delta>: (value kind, value channel, sensitivity, [(channel, comparator, test)])."""
	names = [name for (_, name) in channels]
	value = tag.find("Value")
	sensitivity = 1
	if tag.find("Order") is not None or tag.find("Max") is not None or tag.find("Min") is not None:
		fail("an Order, Max or Min tag, which the tables don't hold")
	if value.get("Type") == "Numeric":
		number = float(text(value))
		if number not in (0.0, 1.0):
			fail("a numeric value that isn't 0 or 1")
		value_kind = int(number)
		value_channel = 0
	else:
		value_kind = 2
		value_channel = names.index(text(value))
	if kind == "Delta":
		sensitivity = float(text(tag.find("Sensitivity"))) if tag.find("Sensitivity") is not None else 1.0
		offset = float(text(tag.find("Offset"))) if tag.find("Offset") is not None else 0.0
		if sensitivity not in (1.0, -1.0) or offset != 0.0:
			fail("a sensitivity that isn't 1 or -1, or an offset")
		sensitivity = int(sensitivity)
	tests = []
	for channel in tag.findall("Channel"):
		if len(channel) != 1 or channel[0].tag not in COMPARATORS:
			fail("a channel test the tables don't hold")
		test = int(text(channel[0]))
		if test < 0 or test > 0xFFFF:
			fail("a channel test outside 16 bits")
		tests.append((names.index(channel.get("Name")), COMPARATORS[channel[0].tag], test))
	return (value_kind, value_channel, sensitivity, tests)


def read_sources(devices, formats, device_id):
	"""The device's sources in the order InputLib has them, and its format's name."""
	sources = []
	format_name = None
	for group in devices[device_id].findall("Sources"):
		if group.get("Type") == "Named":
			(named, named_format) = read_sources(devices, formats, text(group))
			sources += named
			format_name = format_name or named_format
		else:
			format_tag = group.find("Format")
			if format_tag.get("Type") != "Named":
				fail("a format defined in a device")
			format_name = text(format_tag)
			if formats.get(format_name) is None:
				fail("a format the tables don't hold: " + format_name)
			for source in group.findall("Source"):
				kind = source.get("Type")
				generics = [text(generic) for generic in source.findall("Generic")]
				if len(generics) > 2:
					fail("more than two generics")
				rest = source.find("Rest")
				emit = False
				if rest is not None:
					if rest.get("Type") != "Numeric" or float(text(rest)) != 0.0:
						fail("a rest value that isn't 0")
					emit = rest.get("Emit") == "True"
				values = [read_value(tag, kind, formats[format_name]) for tag in source.findall(kind)]
				if kind == "Delta":
					values = values[:1]
				sources.append((text(source.find("Friendly")), generics + [None, None], kind, emit, values))
	return (sources, format_name)


def write_device(lines, prefix, sources):
	lines.append("static const SWinHCP65Source gas%sSources[] =" % prefix)
	lines.append("{")
	for (friendly, generics, kind, emit, values) in sources:
		lines.append("\t{ %s, %s, %s, ISET_%s, %d, %s }," % (quoted(friendly), quoted(generics[0]), quoted(generics[1]), kind,
															len(values), "true" if emit else "false"))
	lines.append("};")
	lines.append("")
	lines.append("static const SWinHCP65Value gas%sValues[] =" % prefix)
	lines.append("{")
	for source in sources:
		for (value_kind, value_channel, sensitivity, tests) in source[4]:
			lines.append("\t{ %d, %d, %d, %d }," % (value_kind, value_channel, sensitivity, len(tests)))
	lines.append("};")
	lines.append("")
	lines.append("static const SWinHCP65Test gas%sTests[] =" % prefix)
	lines.append("{")
	for source in sources:
		for value in source[4]:
			lines.append("\t" + " ".join("{ %d, %s, %d }," % test for test in value[3]))
	lines.append("};")
	lines.append("")


def write_variables(lines, device):
	"""The keyboard's variables, as the calls CInputDevicesReader's ReadVariables1 and ReadVariables2 make."""
	variables = device.find("Variables").findall("Variable")
	lines.append("//noinspection DuplicatedCode: the keyboard's variables, a line each.")
	lines.append("static void WinHCP65KeyboardVariables(CInputDeviceDesc* pcDesc)")
	lines.append("{")
	lines.append("\tCInputDeviceVariableDesc*\t\tpcVariable;")
	lines.append("\tCInputDeviceVariableValueDesc*\tpcValue;")
	lines.append("\tCInputChordDesc*\t\t\t\tpcChord;")
	lines.append("")
	for variable in variables:
		lines.append("\tpcVariable = pcDesc->AddVariable(%s);" % quoted(variable.get("Name")))
		for value in variable.findall("Value"):
			lines.append("\tpcVariable->AddValue(%s);" % quoted(value.get("Name")))
	for variable in variables:
		lines.append("")
		lines.append("\tpcVariable = pcDesc->GetVariable(%s);" % quoted(variable.get("Name")))
		for value in variable.findall("Value"):
			lines.append("\tpcValue = pcVariable->GetValue(%s);" % quoted(value.get("Name")))
			if value.get("Initial") == "True":
				lines.append("\tpcValue->SetInitial(true);")
			chords = [tag for tag in value if tag.tag in ("Active", "Inactive", "Group", "Ordered")]
			if len(chords) > 1 or (chords and chords[0].tag in ("Group", "Ordered")):
				fail("a variable's chord the tables don't hold")
			if chords:
				chord = chords[0]
				call = "AsActive" if chord.tag == "Active" else "AsInactive"
				lines.append("\tpcChord = pcDesc->GetVariableChordDescs()->AddChordDesc(INPUT_DEVICE_VARIABLE_ACTION);")
				if chord.get("Generic"):
					lines.append("\tpcChord->%s(pcDesc->GetCategory()->GetGeneric(%s));" % (call, quoted(chord.get("Generic"))))
				else:
					lines.append("\tpcChord->%s(pcDesc->GetSource(%s), (size)-1);" % (call, quoted(chord.get("Friendly"))))
				lines.append("\tpcValue->AddCondition(pcChord);")
			for condition in value.findall("Variable"):
				lines.append("\tpcValue->AddCondition(pcDesc->GetVariable(%s)->GetValue(%s));" %
							 (quoted(condition.get("Name")), quoted(condition.get("Equals"))))
	lines.append("}")
	lines.append("")


def make():
	devices = read_devices()
	formats = read_formats()
	lines = ["//Written by DeviceTables.py from CommonLibraries' InputLib/xml/Categories.xml and WinInputLib/xml: don't edit it,",
			 "//run the script.  Included by WinHCP65Devices.cpp only.", ""]
	described = []
	for (prefix, device_id) in (("Keyboard", KEYBOARD), ("Mouse", MOUSE)):
		device = devices[device_id]
		(sources, format_name) = read_sources(devices, formats, device_id)
		described.append((prefix, device, sources, format_name))
	categories = read_categories([text(device.find("Category")) for (_, device, _, _) in described])
	for (prefix, device, sources, format_name) in described:
		category = text(device.find("Category"))
		lines.append("static const char* const gasz%sGenerics[] =" % prefix)
		lines.append("{")
		row = "\t"
		for generic in categories[category]:
			if len(row) + len(quoted(generic)) > 110:
				lines.append(row.rstrip())
				row = "\t"
			row += quoted(generic) + ", "
		lines.append(row.rstrip())
		lines.append("};")
		lines.append("")
		lines.append("static const SWinHCP65Channel gas%sChannels[] =" % prefix)
		lines.append("{")
		for (kind, name) in formats[format_name]:
			lines.append("\t{ %s, %s }," % (kind, quoted(name)))
		lines.append("};")
		lines.append("")
		write_device(lines, prefix, sources)
	write_variables(lines, described[0][1])
	lines.append("static const SWinHCP65Device gasDevices[] =")
	lines.append("{")
	for (prefix, device, sources, format_name) in described:
		lines.append("\t{ %s, %s, %s, %s," % (quoted(text(device.find("ID"))), quoted(text(device.find("Friendly"))),
											  quoted(text(device.find("Category"))), quoted(format_name)))
		lines.append("\t  gasz{0}Generics, sizeof(gasz{0}Generics) / sizeof(gasz{0}Generics[0]),".format(prefix))
		lines.append("\t  gas{0}Channels, sizeof(gas{0}Channels) / sizeof(gas{0}Channels[0]),".format(prefix))
		lines.append("\t  gas{0}Sources, sizeof(gas{0}Sources) / sizeof(gas{0}Sources[0]), gas{0}Values, gas{0}Tests,".format(prefix))
		lines.append("\t  %s }," % ("WinHCP65KeyboardVariables" if prefix == "Keyboard" else "NULL"))
	lines.append("};")
	return "\n".join(lines) + "\n"


def main():
	made = make()
	if "-check" in sys.argv[1:]:
		with open(OUTPUT, encoding="utf-8") as file:
			if file.read() != made:
				fail("WinHCP65DeviceTables.h isn't what the descriptions make: run DeviceTables.py")
		return
	with open(OUTPUT, "w", encoding="utf-8", newline="\n") as file:
		file.write(made)


if __name__ == "__main__":
	main()
