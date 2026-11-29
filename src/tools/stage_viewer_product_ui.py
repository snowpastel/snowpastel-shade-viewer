"""Brand Viewer chrome in the staged skin. Grid and service labels use upstream wording."""
from pathlib import Path
import re
from xml.etree import ElementTree


def stage_product_ui(xui: Path):
    product = 'SnowPastel Shade Viewer'
    for locale in sorted(xui.iterdir()):
        for filename in ('menu_login.xml', 'menu_viewer.xml', 'floater_about.xml'):
            path = locale / filename
            if not path.is_file():
                continue
            original = path.read_bytes()
            text = original.decode('utf-8')
            # Work on the original attribute bytes so localized XML entities survive.
            def brand_label(match):
                tag = match.group()
                if not re.search(r'\bname="(?:About Second Life|Quit|floater_about)"', tag):
                    return tag
                return tag.replace('[CAPITALIZED_APP_NAME]', product).replace('[APP_NAME]', product)

            text = re.sub(r'<(?:menu_item_call|floater)\s[^>]*>', brand_label, text)
            if text.encode('utf-8') != original:
                ElementTree.fromstring(text)
                path.write_bytes(text.encode('utf-8'))
    # The upstream Japanese splash says "installing" on every normal launch.
    ja = xui / 'ja' / 'strings.xml'
    original = ja.read_bytes()
    text = original.decode('utf-8')
    loading = ElementTree.fromstring(text).find("string[@name='StartupLoading']")
    if loading is not None and loading.text and 'インストール中' in loading.text:
        ja.write_bytes(text.replace(loading.text.strip(), '[APP_NAME]を起動中…').encode('utf-8'))
