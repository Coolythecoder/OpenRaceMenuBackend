"""Inventory regressions using small declarations, without third-party source."""
from pathlib import Path
import re
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import api_inventory as audit


class InventoryTests(unittest.TestCase):
    def test_native_definition_locations(self):
        source = "    void Revert() override\n    {\n        ItemInterface::Revert();\n    }"
        body, inline = audit.native_implementation("Revert")
        self.assertIsNone(re.search(body, source, re.M))
        self.assertEqual(re.search(inline, source, re.M).start(), 0)
        getter = audit.native_implementation("GetDefaultTexture")[0]
        self.assertRegex("std::string& Provider::GetDefaultTexture()\n{", getter)
        self.assertNotRegex("std::string& Provider::GetDefaultTexture();", getter)

    def test_top_level_slots(self):
        source = """
            class IExample;
            class IExample : public IBase {
            public:
                virtual ~IExample() {}
                struct Visitor { virtual void Ignore() = 0; };
                // virtual void Ignore();
                virtual std::uint32_t
                    GetVersion() = 0;
                /* virtual void Ignore() {} */
                virtual void OnAttach(const Info*) { if (p) { p->Visit(); } }
                virtual bool Extra(std::uint32_t id);
            };
            class Other { virtual void Ignore(); };
        """
        self.assertEqual(audit.declarations(source, "IExample"),
                         ["IExample", "GetVersion", "OnAttach", "Extra"])
        self.assertEqual(audit.declarations(source, "Unknown"), [])
        with self.assertRaises(ValueError):
            audit.declarations("struct Incomplete { virtual void Read();", "Incomplete")

    def test_independent_registrations(self):
        script = """
            another->RegisterLatentFunction<bool>(
                "Work", "DifferentOwner", &other::Run);
            registry->RegisterFunction("Extra", "New", lambda);
        """
        self.assertEqual(audit.registrations(script, "Papyrus"),
                         [("Work", "DifferentOwner"), ("Extra", "New")])
        self.assertEqual(audit.registrations(
            'g_interfaceMap . AddInterface ("Another", &another);', "Native"), ["Another"])
        self.assertEqual(audit.registrations(
            'SKEERegisterScaleformFunction<New>(movie, view, "Another");', "Scaleform"), ["Another"])
        for kind, sample in [
            ("Papyrus", 'registry->RegisterFunction(key, "New", f);'),
            ("Native", 'g_interfaceMap.AddInterface(key, service);'),
            ("Scaleform", 'SKEERegisterScaleformFunction<New>(root, view, key);'),
        ]:
            with self.assertRaises(ValueError):
                audit.registrations(sample, kind)

    def test_duplicate_and_renamed_entries(self):
        audit.check_names("test", ["One", "Two"], ["Two", "One"])
        for actual in [["One"], ["One", "one"], ["One", "Two", "One"]]:
            with self.assertRaises(ValueError):
                audit.check_names("test", actual, ["One", "Two"])


if __name__ == "__main__":
    unittest.main()
