"""tools/editions_editor.py: Save rewrites only the [[edition]] blocks and the options' editions lists."""
import os
import shutil
import sys
import tempfile
import tomllib
import unittest

sys.path.insert(0, os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "tools"))
import editions_editor as ed  # noqa: E402


class Save(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.mkdtemp()
        self.path = os.path.join(self.dir, "features.toml")
        shutil.copy(ed.TOML, self.path)
        self.old = (ed.TOML, ed.GENERATORS)
        ed.TOML, ed.GENERATORS = self.path, []
        with open(self.path, "rb") as f:
            self.d = tomllib.load(f)
        with open(self.path) as f:
            self.text = f.read()

    def tearDown(self):
        ed.TOML, ed.GENERATORS = self.old
        shutil.rmtree(self.dir)

    def body(self):
        return {"editions": [dict(e) for e in self.d["edition"]],
                "options": {o["id"]: list(o["editions"]) for o in self.d["option"]}}

    def test_same_data_leaves_the_file_as_it_was(self):
        self.assertEqual(ed.save(self.body())[0], 200)
        with open(self.path) as f:
            self.assertEqual(f.read(), self.text)

    def test_a_tick_changes_only_that_option(self):
        b = self.body()
        first = self.d["edition"][0]["id"]
        needed = {n for o in self.d["option"] for n in o.get("needs", [])}
        oid = next(o["id"] for o in self.d["option"] if first in o["editions"] and o["id"] not in needed)
        b["options"][oid].remove(first)
        self.assertEqual(ed.save(b)[0], 200)
        with open(self.path, "rb") as f:
            d = tomllib.load(f)
        for o, n in zip(self.d["option"], d["option"], strict=True):
            want = [x for x in o["editions"] if not (o["id"] == oid and x == first)]
            self.assertEqual(n["editions"], want, o["id"])
        self.assertEqual(d["menu"], self.d["menu"])

    def test_rename_add_and_remove_editions(self):
        b = self.body()
        b["editions"][0]["name"] = "Home"
        b["editions"].append({"id": "contest", "name": "Contest", "purpose": "For contests."})
        b["options"][self.d["option"][0]["id"]].append("contest")
        self.assertEqual(ed.save(b)[0], 200)
        with open(self.path, "rb") as f:
            d = tomllib.load(f)
        self.assertEqual(d["edition"][0]["name"], "Home")
        self.assertEqual(d["edition"][-1]["id"], "contest")
        self.assertIn("contest", d["option"][0]["editions"])
        b["editions"].pop()
        b["options"] = {k: [x for x in v if x != "contest"] for k, v in b["options"].items()}
        self.assertEqual(ed.save(b)[0], 200)
        with open(self.path, "rb") as f:
            self.assertEqual(len(tomllib.load(f)["edition"]), len(self.d["edition"]))

    def test_refused(self):
        b = self.body()
        for e in b["editions"]:
            e["default"] = False
        self.assertEqual(ed.save(b)[0], 400)
        b = self.body()
        b["options"].popitem()
        self.assertEqual(ed.save(b)[0], 400)
        b = self.body()
        b["editions"][0]["id"] = "Bad Id"
        self.assertEqual(ed.save(b)[0], 400)
        with open(self.path) as f:
            self.assertEqual(f.read(), self.text)


    def unchanged(self):
        with open(self.path) as f:
            self.assertEqual(f.read(), self.text)

    def test_what_the_generators_refuse_is_never_written(self):
        b = self.body()
        b["editions"][0]["id"] = "field_day"  # gen_editions: letters and digits only
        self.assertEqual(ed.save(b)[0], 400)
        b = self.body()
        b["editions"][0]["purpose"] = "home\rupload_command = x"
        self.assertEqual(ed.save(b)[0], 400)
        b = self.body()
        b["options"][self.d["option"][0]["id"]] = []  # an option another needs, taken out
        needy = [o for o in self.d["option"] if o.get("needs")]
        if needy:
            b["options"][needy[0]["needs"][0]] = []
            self.assertEqual(ed.save(b)[0], 400)
        self.unchanged()

    def test_extra_fields_and_comments_stay(self):
        text = self.text.replace('[[edition]]\nid = "', '[[edition]]\nid = "', 1)
        i = text.index("[[edition]]", text.index("[[edition]]") + 1)
        text = text[:i] + "# a comment between editions\n" + text[i:]
        j = text.index("\n", text.index('purpose = ', text.index("[[edition]]"))) + 1
        text = text[:j] + 'note = "kept"\n' + text[j:]
        with open(self.path, "w") as f:
            f.write(text)
        self.assertEqual(ed.save(self.body())[0], 200)
        with open(self.path) as f:
            out = f.read()
        self.assertIn("# a comment between editions", out)
        self.assertIn('note = "kept"', out)

    def test_a_failing_generator_puts_the_file_back(self):
        ed.GENERATORS = [["-c", "import sys; sys.exit(1)"]]
        b = self.body()
        b["editions"][0]["name"] = "Home"
        self.assertEqual(ed.save(b)[0], 500)
        self.unchanged()


class Requests(unittest.TestCase):
    def test_only_this_page_may_save(self):
        ok = {"Host": "127.0.0.1:8765", "Content-Type": "application/json"}
        self.assertTrue(ed.allowed(ok, 8765))
        self.assertTrue(ed.allowed(dict(ok, Origin="http://127.0.0.1:8765"), 8765))
        self.assertFalse(ed.allowed(dict(ok, Origin="https://example.com"), 8765))
        self.assertFalse(ed.allowed(dict(ok, Host="evil.example:8765"), 8765))
        self.assertFalse(ed.allowed({"Host": "127.0.0.1:8765", "Content-Type": "text/plain"}, 8765))

if __name__ == "__main__":
    unittest.main()
