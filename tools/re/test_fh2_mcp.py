"""Read-only adapter and optional real SDK transport tests."""
import json
import os
from pathlib import Path
import sys
import unittest
from unittest.mock import call, patch
import xml.etree.ElementTree as ET

import fh2_mcp as adapter


class Adapter(unittest.TestCase):
    def test_untrusted_paths_and_limits(self):
        for key in ("-h", "C:/path", "/abs", "../path", "foo\\file", "x\x00"):
            with self.assertRaises(ValueError):
                adapter.inspect_asset("fev", key)
        for term, limit in (("", 1), ("test", 0), ("x", True), ("foo", 21)):
            with self.assertRaises(ValueError):
                adapter.lookup(term, limit)

    @patch.dict(os.environ, clear=True)
    def test_missing_roots(self):
        for operation in (adapter.inspect_series, lambda: adapter.inspect_capture("draws"),
                          lambda: adapter.inspect_asset("event", "1"), lambda: adapter.inspect_activation(217)):
            with self.assertRaisesRegex(ValueError, "Missing server configuration"):
                operation()

    def test_activation_requires_numeric_event_before_mounting(self):
        with patch.object(adapter, "_mount") as mount:
            for bad in (True, 0, -1, 10**9, 217.0, None, "217", "../player", "C:/file", "--source", [217]):
                with self.subTest(bad=bad), self.assertRaises(ValueError):
                    adapter.inspect_activation(bad)
            mount.assert_not_called()

    def test_activation_resolves_only_configured_inputs(self):
        objects = ET.fromstring('<GameObjs><Obj GameplayID="Entry"><Pos x="1" y="-2" z="3"/></Obj></GameObjs>')
        activities = ET.fromstring('<ActivityManager><Activity type="ActivityCareerEventActivation" name="e17">'
                                   '<TriggerZone object="Entry" radius="25" maxMPH="45"/></Activity></ActivityManager>')
        config = {"SHIFT_FH2_ISO": __file__, "SHIFT_FH2_TU": str(Path(__file__).parent),
                  "SHIFT_RE_TOOL": adapter.__file__}
        with patch.dict(os.environ, config), patch.object(adapter.Mount, "xml", autospec=True,
                                                         side_effect=[objects, activities] * 2) as reader:
            result = adapter.inspect_activation(17)
            mount = reader.call_args_list[0].args[0]
            self.assertEqual((mount.source, mount.update, mount.tool), tuple(Path(p).resolve() for p in config.values()))
            self.assertEqual(reader.call_args_list, [call(mount, "media/tracks/anthem/ribbon_00/gameobjs.xml"),
                                                    call(mount, "media/gamemodes.zip", adapter.ACTIVITIES)])
            self.assertEqual(result["detail"], {"event_id": 17, "position": [1, -2, 3], "radius": 25, "max_mph": 45})
            with self.assertRaisesRegex(ValueError, "No solo activation"):
                adapter.inspect_activation(18)


@unittest.skipUnless(os.getenv("SHIFT_MCP_AUDIT") == "1", "requires local SDK, media, index and recordings")
class Transport(unittest.IsolatedAsyncioTestCase):
    async def test_private_stdio(self):
        from mcp import ClientSession, StdioServerParameters
        from mcp.client.stdio import stdio_client

        params = StdioServerParameters(command=sys.executable, args=["-B", str(Path(adapter.__file__).resolve())],
                                       env=dict(os.environ))
        async with stdio_client(params) as (rx, tx), ClientSession(rx, tx) as client:
            await client.initialize()
            self.assertEqual({tool.name for tool in (await client.list_tools()).tools},
                             {"lookup", "inspect_asset", "inspect_activation", "inspect_capture", "inspect_series",
                              "inspect_progress"})

            async def run(name, **kwargs):
                result = await client.call_tool(name, kwargs)
                self.assertFalse(result.isError, result.content[0].text[:200])
                return result.structuredContent or json.loads(result.content[0].text)

            data = await run("lookup", term="82ED2A38")
            self.assertTrue(data["index"]["matches"]["functions"])
            if os.getenv("SHIFT_EXPECT_CLAIM"):
                self.assertIn(os.environ["SHIFT_EXPECT_CLAIM"], [c["id"] for c in data["evidence"]["claims"]])
            self.assertTrue((await run("inspect_asset", kind="event", key="314", car_id=2161))
                            ["detail"]["campaign_bucket_match"])
            self.assertTrue((await run("inspect_asset", kind="cue", key="Accept"))["detail"]["resolved"])
            self.assertTrue((await run("inspect_asset", kind="ui4", key="h_map"))["detail"]["contracts"])
            zone = await run("inspect_activation", event_id=217)
            self.assertEqual(zone["detail"], {"event_id": 217, "position": [9495.605469, 154.071701, -6045],
                                              "radius": 30, "max_mph": 150})
            self.assertEqual(len(zone["inputs"]), 2)
            for bad in (208, "../path"):
                self.assertTrue((await client.call_tool("inspect_activation", {"event_id": bad})).isError)
            self.assertGreater((await run("inspect_capture", kind="draws"))["draws"], 0)
            requests = await run("inspect_capture", kind="ui_activity")
            self.assertTrue(requests["observations"])
            self.assertIsNone(requests["scene_transitions"])
            self.assertTrue((await run("inspect_capture", kind="snapshots"))["detail"])
            error = await client.call_tool("inspect_asset", {"kind": "fev", "key": "../path"})
            self.assertTrue(error.isError)
            if os.getenv("SHIFT_PLAYER_DATABASE"):
                progress = await run("inspect_progress", set_id=1)
                self.assertTrue(progress["events"])
                if os.getenv("SHIFT_FORZA_PROFILE_BODY"):
                    self.assertIn("won", progress["championship"])
            if os.getenv("SHIFT_SERIES_RUN"):
                result = await run("inspect_series")
                self.assertEqual(len(result["races"]), 4)
                self.assertEqual([r["route"] for r in result["events"]], [r["route"] for r in result["races"]])
