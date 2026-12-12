"""Structural inventory for specific UTF-8 retail files rejected by a strict XML parser.

Scan the original characters without transforming them or recovering broken tags.
As in libs/audio/src/xml.cpp, quoted values may contain literal ampersands and
comments end at the first terminator. This reads names only, never decoded values.
"""

from collections import Counter, defaultdict
import re


CREDITS = {"media/ui/credits.xml", "media/ui/credits2.xml"}
UI_AUDIO = "media/audio/ui/ui4audio.xml"
RADIO = "media/audio/radio/radiosystem.xml"
BANKS = "media/audio/radio/radiosoundbankinfo_music.xml"
ROOTS = {**dict.fromkeys(CREDITS, "credits"), UI_AUDIO: "ui4audio", RADIO: "RadioSystem", BANKS: "SoundBanks"}
NAME = re.compile(r"[A-Za-z_][A-Za-z0-9_.-]*")
SPACE = re.compile(r"[ \t\r\n]*")
ATTRIBUTE = re.compile(r"""([A-Za-z0-9_][A-Za-z0-9_.-]*)\s*=\s*(?:"([^"<]*)"|'([^'<]*)')""", re.ASCII)
DECLARATION = re.compile(r'<\?xml version="1\.0" encoding="utf-8"\?>', re.IGNORECASE)


def literal_count(value, allowed):
    count = value.count("&")
    if count and (not allowed or re.search(r"&(?![ A-Za-z©])|&[A-Za-z_][\w.:-]*;", value)):
        raise ValueError("unsupported entity or ampersand context")
    return count


def scan_schema(key, data):
    """Return a complete name inventory for a recognized form or reject the entire file."""
    if key not in ROOTS:
        raise ValueError("unrecognized asset")
    text = data.decode("utf-8-sig", errors="strict")
    if re.search(r"[\x00-\x08\x0b\x0c\x0e-\x1f\ufffe\uffff]", text):
        raise ValueError("invalid XML character")
    declaration = DECLARATION.match(text)
    pos = declaration.end() if declaration else 0
    stack = []
    tags = Counter()
    attributes = defaultdict(set)
    literal_ampersands = embedded_starts = pan_levels = duplicate_cues = 0
    while pos < len(text):
        if text[pos] != "<":
            end = text.find("<", pos)
            end = len(text) if end == -1 else end
            value = text[pos:end]
            if (not stack and value.strip()) or "]]>" in value:
                raise ValueError("unexpected text")
            literal_ampersands += literal_count(value, key in CREDITS and stack and
                                               stack[-1] in {"body", "header", "subheader"})
            pos = end
            continue
        if text.startswith("<!--", pos):
            end = text.find("-->", pos + 4)
            if end == -1:
                raise ValueError("unterminated comment")
            body = text[pos + 4:end]
            inner = body.count("<!--")
            if (inner and key != UI_AUDIO) or body.count("--") != inner or body.endswith("-"):
                raise ValueError("unsupported comment form")
            embedded_starts += inner
            pos = end + 3
            continue
        closing = text.startswith("</", pos)
        element = NAME.match(text, pos + (2 if closing else 1))
        if not element:
            raise ValueError("invalid element or unsupported declaration")
        tag, pos = element.group(), element.end()
        if closing:
            pos = SPACE.match(text, pos).end()
            if not stack or tag != stack.pop() or not text.startswith(">", pos):
                raise ValueError("mismatched closing tag")
            pos += 1
            continue
        if not stack and (tags or tag != ROOTS[key]):
            raise ValueError("unexpected root")
        tags[tag] += 1
        names = set()
        while True:
            start = SPACE.match(text, pos).end()
            if text.startswith("/>", start):
                pos = start + 2
                break
            if text.startswith(">", start):
                stack.append(tag)
                pos = start + 1
                break
            match = ATTRIBUTE.match(text, start)
            if start == pos or not match:
                raise ValueError(f"malformed attribute at character {start}")
            attr, pos = match[1], match.end()
            # Shift accepts leading digits in names and stores repeated attributes
            # in source order. Record occurrences without choosing a value.
            if attr[0].isdigit():
                if (key, tag, attr) != (RADIO, "RadioStation", "3dPanLevel"):
                    raise ValueError("unexpected numeric attribute")
                pan_levels += 1
            if attr in names:
                if (key, tag, attr) != (UI_AUDIO, "event", "cue"):
                    raise ValueError("unexpected duplicate attribute")
                duplicate_cues += 1
            names.add(attr)
            allowed = ((key == BANKS and tag == "Bank" and attr == "Name") or
                       (key == RADIO and tag == "MusicTrack" and attr in {"name", "artist", "fmodname"}))
            literal_ampersands += literal_count(match[2] if match[2] is not None else match[3], allowed)
        attributes[tag].update(names)
    if stack or not tags or not (literal_ampersands or embedded_starts):
        raise ValueError("incomplete document or no recognized syntax exception")
    return {"encoding": "utf-8", "root": ROOTS[key], "tag_counts": dict(sorted(tags.items())),
            "attributes_by_tag": {k: sorted(v) for k, v in sorted(attributes.items()) if v},
            "literal_ampersands": literal_ampersands, "embedded_comment_starts": embedded_starts,
            "numeric_3dPanLevel": pan_levels, "duplicate_event_cue": duplicate_cues}
