# settings_editor.py
#
# Game/Settings/System/ 配下の実行環境ごとの設定ファイル
# (Application_Settings.json / Renderer_Settings.json / InputConfig.json)
# を生成・編集するための開発者向け簡易ツール。
#
# Application / Renderer タブはフィールド単位のフォーム編集。
# InputConfig タブはボタン名を行とした表形式編集（keyboard/gamepadはカンマ区切り）。
#
# 各タブ共通の操作:
# - 再読み込み: System 側があれば読み込み、無ければデフォルト値をテンプレートとして表示
# - 保存    : System 側のパスに書き出す（無ければ生成）
# - デフォルトを表示 : デフォルト値を読み込み直す（保存はしない）
#
# 依存は標準ライブラリのみ（tkinter / json）。
import argparse
import json
import os
import sys
import tempfile
from copy import deepcopy
from pathlib import Path
import tkinter as tk
from tkinter import ttk, messagebox, colorchooser

REPO_ROOT = Path(__file__).resolve().parents[2]


def get_path(data, path, default=None):
    cur = data
    for key in path:
        if not isinstance(cur, dict) or key not in cur:
            return default
        cur = cur[key]
    return cur


def set_path(data, path, value):
    cur = data
    for key in path[:-1]:
        cur = cur.setdefault(key, {})
    cur[path[-1]] = value


class ScrollableFrame(ttk.Frame):
    """マウスホイール対応の縦スクロール可能な入れ物。中身は self.inner に配置する。"""

    def __init__(self, parent):
        super().__init__(parent)
        self.canvas = tk.Canvas(self, highlightthickness=0)
        scrollbar = ttk.Scrollbar(self, orient="vertical", command=self.canvas.yview)
        self.inner = ttk.Frame(self.canvas)

        self.inner.bind(
            "<Configure>",
            lambda e: self.canvas.configure(scrollregion=self.canvas.bbox("all")),
        )

        self.canvas.create_window((0, 0), window=self.inner, anchor="nw")
        self.canvas.configure(yscrollcommand=scrollbar.set)

        self.canvas.pack(side="left", fill="both", expand=True)
        scrollbar.pack(side="right", fill="y")

        self.canvas.bind("<Enter>", lambda e: self._bind_mousewheel())
        self.canvas.bind("<Leave>", lambda e: self._unbind_mousewheel())

    def _bind_mousewheel(self):
        self.canvas.bind_all("<MouseWheel>", self._on_mousewheel)
        self.canvas.bind_all("<Button-4>", self._on_mousewheel)
        self.canvas.bind_all("<Button-5>", self._on_mousewheel)

    def _unbind_mousewheel(self):
        self.canvas.unbind_all("<MouseWheel>")
        self.canvas.unbind_all("<Button-4>")
        self.canvas.unbind_all("<Button-5>")

    def _on_mousewheel(self, event):
        if event.num == 4:
            self.canvas.yview_scroll(-1, "units")
        elif event.num == 5:
            self.canvas.yview_scroll(1, "units")
        else:
            step = 1 if sys.platform == "darwin" else 120
            self.canvas.yview_scroll(int(-event.delta / step), "units")


def merge_patch(base, patch):
    """ランチャーと同じ JSON Merge Patch。配列は置換、null は削除。"""
    if not isinstance(patch, dict):
        return patch
    result = dict(base) if isinstance(base, dict) else {}
    for key, value in patch.items():
        if value is None:
            result.pop(key, None)
        else:
            result[key] = merge_patch(result.get(key), value)
    return result


def read_settings(path):
    data = json.loads(path.read_text(encoding="utf-8"))
    if not isinstance(data, dict):
        raise ValueError(f"{path} のルートはオブジェクトにしてください")
    if path.name == "Application_Settings.json" and "debug" in data:
        data["developerMode"] = {**data.pop("debug"), **data.get("developerMode", {})}
    return data


def save_settings(path, data):
    text = json.dumps(data, indent=2, ensure_ascii=False, allow_nan=False) + "\n"
    path.parent.mkdir(parents=True, exist_ok=True)
    tmp = tempfile.NamedTemporaryFile(mode="w", encoding="utf-8", dir=path.parent, delete=False)
    try:
        with tmp:
            tmp.write(text)
        os.replace(tmp.name, path)
    finally:
        Path(tmp.name).unlink(missing_ok=True)


class SettingsTab(ttk.Frame):
    """設定の既定ファイルとユーザー用ファイルを区別し、タブごとの読み込みと保存を共通化する。"""

    def __init__(self, parent, directory, filename):
        super().__init__(parent, padding=8)
        self.default_path = directory / "ToyLib/Settings" / filename
        self.user_path = directory / "Game/Settings/System" / filename
        bar = ttk.Frame(self)
        bar.pack(fill=tk.X, pady=(0, 6))
        ttk.Button(bar, text="再読み込み", command=self.load).pack(side=tk.LEFT)
        self.save_button = ttk.Button(bar, text="保存", command=self.save)
        self.save_button.pack(side=tk.LEFT, padx=6)
        ttk.Button(bar, text="デフォルトを表示", command=lambda: self.load(True)).pack(side=tk.LEFT)
        self.status_var = tk.StringVar()
        ttk.Label(self, textvariable=self.status_var, wraplength=840).pack(fill=tk.X, pady=(0, 6))
        self.scroll = ScrollableFrame(self)
        self.scroll.pack(fill=tk.BOTH, expand=True)
        self.load()

    def load(self, defaults=False):
        self.save_button.state(["disabled"])
        try:
            self.data = read_settings(self.default_path)
            if not defaults and self.user_path.exists():
                self.data = merge_patch(self.data, read_settings(self.user_path))
                status = "読み込み済み"
            else:
                status = "デフォルト表示中（未保存）"
            self.rebuild()
        except (OSError, ValueError, TypeError, AttributeError, tk.TclError) as error:
            self.status_var.set(f"読み込み失敗（保存不可）  {error}")
            return
        self.status_var.set(f"{status}  {self.user_path}")
        self.save_button.state(["!disabled"])

    def save(self):
        if self.save_button.instate(["disabled"]):
            return
        try:
            data = deepcopy(self.data)
            self.apply_fields(data)
            save_settings(self.user_path, data)
        except (OSError, ValueError, TypeError, tk.TclError) as error:
            messagebox.showerror(self.user_path.name, f"保存に失敗しました:\n{error}")
            return
        self.data = data
        self.status_var.set(f"保存しました  {self.user_path}")


class ButtonTableTab(SettingsTab):
    """操作ボタンごとの入力割り当てを行単位で編集する。"""

    def rebuild(self):
        for child in self.scroll.inner.winfo_children():
            child.destroy()
        self.rows = []

        buttons = self.data.get("buttons", {})

        header = ttk.Frame(self.scroll.inner)
        header.pack(fill=tk.X, padx=4, pady=(4, 2), anchor="w")
        ttk.Label(header, text="ボタン", width=12, font=("", 10, "bold")).grid(
            row=0, column=0, padx=(4, 8)
        )
        ttk.Label(header, text="キーボード（カンマ区切り）", width=30, font=("", 10, "bold")).grid(
            row=0, column=1, padx=4
        )
        ttk.Label(header, text="ゲームパッド（カンマ区切り）", width=30, font=("", 10, "bold")).grid(
            row=0, column=2, padx=4
        )

        for button_name, binding in buttons.items():
            row = ttk.Frame(self.scroll.inner)
            row.pack(fill=tk.X, padx=4, pady=1, anchor="w")

            ttk.Label(row, text=button_name, width=12).grid(row=0, column=0, padx=(4, 8))

            if not isinstance(binding, dict):
                raise ValueError(f"{button_name} の割り当てはオブジェクトにしてください")
            keyboard = binding.get("keyboard", [])
            gamepad = binding.get("gamepad", [])
            if not isinstance(keyboard, list) or not isinstance(gamepad, list):
                raise ValueError(f"{button_name} の keyboard と gamepad は配列にしてください")

            kb_var = tk.StringVar(value=", ".join(keyboard))
            gp_var = tk.StringVar(value=", ".join(gamepad))

            ttk.Entry(row, textvariable=kb_var, width=32).grid(row=0, column=1, padx=4)
            ttk.Entry(row, textvariable=gp_var, width=32).grid(row=0, column=2, padx=4)

            self.rows.append((button_name, kb_var, gp_var))

    def apply_fields(self, data):
        for name, keyboard, gamepad in self.rows:
            binding = data["buttons"][name]
            for device, var in (("keyboard", keyboard), ("gamepad", gamepad)):
                names = [item.strip() for item in var.get().split(",") if item.strip()]
                # キーを省略すると次回の読み込みでデフォルトの割り当てが復活する。
                if names or device in binding:
                    binding[device] = names


class FormTab(SettingsTab):
    """項目の定義からフォームを作り、入力値を設定データの対応する階層へ書き戻す。"""

    def __init__(self, parent, directory, filename, field_groups):
        self.field_groups = field_groups
        super().__init__(parent, directory, filename)

    def apply_fields(self, data):
        for path, reader in self.field_readers:
            set_path(data, path, reader())

    def rebuild(self):
        for child in self.scroll.inner.winfo_children():
            child.destroy()
        self.field_readers = []

        for group_title, fields in self.field_groups:
            if group_title:
                container = ttk.LabelFrame(self.scroll.inner, text=group_title)
            else:
                container = ttk.Frame(self.scroll.inner)
            container.pack(fill=tk.X, padx=4, pady=4, anchor="w")

            for row, (path, label, kind, extra) in enumerate(fields):
                self._build_field(container, row, path, label, kind, extra)

    def _build_field(self, parent, row, path, label, kind, extra):
        """項目の型に合わせた入力欄を作り、保存時に値を取り出す関数を登録する。"""
        ttk.Label(parent, text=label).grid(row=row, column=0, sticky="w", padx=(4, 8), pady=2)
        value = get_path(self.data, path)

        if kind == "str":
            var = tk.StringVar(value="" if value is None else str(value))
            ttk.Entry(parent, textvariable=var, width=40).grid(row=row, column=1, sticky="w", pady=2)
            self.field_readers.append((path, lambda v=var: v.get()))

        elif kind == "int":
            var = tk.StringVar(value="0" if value is None else str(value))
            ttk.Entry(parent, textvariable=var, width=12).grid(row=row, column=1, sticky="w", pady=2)
            self.field_readers.append((path, lambda v=var: int(v.get())))

        elif kind == "float":
            var = tk.StringVar(value="0.0" if value is None else str(value))
            ttk.Entry(parent, textvariable=var, width=12).grid(row=row, column=1, sticky="w", pady=2)
            self.field_readers.append((path, lambda v=var: float(v.get())))

        elif kind == "volume":
            original = 1.0 if value is None else value
            percent = int(original * 100 + 0.5)
            var = tk.IntVar(value=percent)
            tk.Scale(parent, variable=var, from_=0, to=100, orient=tk.HORIZONTAL,
                     length=240, resolution=1).grid(row=row, column=1, sticky="w")
            # 別の設定だけを変更したときは元の音量の精度を保つ。
            self.field_readers.append((path, lambda: original if var.get() == percent else var.get() / 100.0))

        elif kind == "bool":
            var = tk.BooleanVar(value=bool(value))
            ttk.Checkbutton(parent, variable=var).grid(row=row, column=1, sticky="w", pady=2)
            self.field_readers.append((path, lambda v=var: bool(v.get())))

        elif kind == "choice":
            var = tk.StringVar(value="" if value is None else str(value))
            ttk.Combobox(
                parent, textvariable=var, values=extra["choices"], state="readonly", width=10
            ).grid(row=row, column=1, sticky="w", pady=2)
            self.field_readers.append((path, lambda v=var: v.get()))

        elif kind == "vec3":
            vec = value if isinstance(value, list) and len(value) == 3 else [0.0, 0.0, 0.0]
            vars3 = [tk.StringVar(value=str(vec[i])) for i in range(3)]
            frame = ttk.Frame(parent)
            frame.grid(row=row, column=1, sticky="w", pady=2)
            for i in range(3):
                ttk.Entry(frame, textvariable=vars3[i], width=8).pack(side=tk.LEFT, padx=2)
            self.field_readers.append((path, lambda vs=vars3: [float(v.get()) for v in vs]))

        elif kind == "color3":
            vec = value if isinstance(value, list) and len(value) == 3 else [1.0, 1.0, 1.0]
            vars3 = [tk.StringVar(value=str(vec[i])) for i in range(3)]
            frame = ttk.Frame(parent)
            frame.grid(row=row, column=1, sticky="w", pady=2)
            for i in range(3):
                ttk.Entry(frame, textvariable=vars3[i], width=6).pack(side=tk.LEFT, padx=2)
            swatch = tk.Label(frame, text="  ", relief="sunken", width=3)
            swatch.pack(side=tk.LEFT, padx=(6, 2))

            def update_swatch():
                try:
                    rgb = [max(0.0, min(1.0, float(v.get()))) for v in vars3]
                    swatch.configure(
                        bg="#%02x%02x%02x" % tuple(int(c * 255) for c in rgb)
                    )
                except ValueError:
                    pass

            def pick(vs=vars3):
                update_swatch()
                result = colorchooser.askcolor(color=swatch.cget("bg"), parent=self)
                if result and result[0]:
                    r, g, b = result[0]
                    vs[0].set(f"{r / 255:.3f}")
                    vs[1].set(f"{g / 255:.3f}")
                    vs[2].set(f"{b / 255:.3f}")
                    update_swatch()

            ttk.Button(frame, text="選択...", command=pick).pack(side=tk.LEFT, padx=(6, 0))
            update_swatch()
            self.field_readers.append((path, lambda vs=vars3: [float(v.get()) for v in vs]))

        else:
            raise ValueError(f"unknown field kind: {kind}")


APPLICATION_FIELDS = [
    ("基本", [
        (("renderer_backend",), "レンダラー", "choice", {"choices": ["VK", "GL"]}),
        (("target_fps",), "目標FPS (0=無制限)", "int", {}),
    ]),
    ("画面", [
        (("screen", "screen_width"), "幅", "int", {}),
        (("screen", "screen_height"), "高さ", "int", {}),
        (("screen", "fullscreen"), "フルスクリーン", "bool", {}),
        (("screen", "fullscreen_use_setting_resolution"), "全画面でもこの解像度", "bool", {}),
    ]),
    ("サウンド", [
        (("sound", "master_volume"), "マスターボリューム (%)", "volume", {}),
        (("sound", "bgm_volume"), "BGMボリューム (%)", "volume", {}),
    ]),
    ("開発機能", [
        (("developerMode", "enabled"), "開発者モード (Developer Mode)", "bool", {}),
        (("developerMode", "editorWindow"), "エディタを別ウィンドウで開く", "bool", {}),
    ]),
]

RENDERER_FIELDS = [
    ("基本", [
        (("shader_path",), "シェーダーパス", "str", {}),
        (("vsync",), "VSync", "bool", {}),
        (("perspectiveFOV",), "視野角 (FOV)", "float", {}),
    ]),
    ("カメラ", [
        (("camera", "position"), "初期位置 (x, y, z)", "vec3", {}),
    ]),
    ("カラー", [
        (("clearColor",), "背景色", "color3", {}),
        (("wireColor",), "ワイヤーフレーム色", "color3", {}),
        (("obbColor",), "OBB色", "color3", {}),
        (("attackColliderColor",), "攻撃判定の色", "color3", {}),
        (("ambient",), "アンビエント", "color3", {}),
        (("specular",), "スペキュラ", "color3", {}),
    ]),
    ("ディレクショナルライト", [
        (("directionalLight", "diffuse"), "拡散色", "color3", {}),
        (("directionalLight", "position"), "位置 (x, y, z)", "vec3", {}),
        (("directionalLight", "target"), "注視点 (x, y, z)", "vec3", {}),
    ]),
    ("フォグ", [
        (("fog", "maxDist"), "最大距離", "float", {}),
        (("fog", "minDist"), "最小距離", "float", {}),
        (("fog", "color"), "色", "color3", {}),
    ]),
    ("シャドウ", [
        (("shadow", "enable"), "有効", "bool", {}),
        (("shadow", "near"), "Near", "float", {}),
        (("shadow", "far"), "Far", "float", {}),
        (("shadow", "bias"), "バイアス", "float", {}),
        (("shadow", "ortho_width"), "Ortho幅", "float", {}),
        (("shadow", "ortho_height"), "Ortho高さ", "float", {}),
        (("shadow", "resolution_width"), "解像度 (幅)", "int", {}),
        (("shadow", "resolution_height"), "解像度 (高さ)", "int", {}),
    ]),
    ("Validation Layer (VK専用)", [
        (("validation", "enable"), "有効", "bool", {}),
        (("validation", "gpu_assisted"), "GPU-Assisted", "bool", {}),
    ]),
]


def main():
    parser = argparse.ArgumentParser(description="ランチャーを起動せずにシステム設定を編集します。")
    parser.add_argument("--root", type=Path, default=REPO_ROOT,
                        help="ToyLib と Game のあるディレクトリ（既定はリポジトリのルート）")
    directory = parser.parse_args().root.resolve()
    if not (directory / "ToyLib/Settings").is_dir():
        parser.error(f"{directory} に ToyLib/Settings がありません")
    root = tk.Tk()
    root.title("ToyLib Studio Settings Editor")
    root.geometry("900x700")
    notebook = ttk.Notebook(root)
    notebook.pack(fill=tk.BOTH, expand=True)
    notebook.add(FormTab(notebook, directory, "Application_Settings.json", APPLICATION_FIELDS),
                 text="Application")
    notebook.add(FormTab(notebook, directory, "Renderer_Settings.json", RENDERER_FIELDS),
                 text="Renderer")
    notebook.add(ButtonTableTab(notebook, directory, "InputConfig.json"), text="InputConfig")
    root.mainloop()


if __name__ == "__main__":
    main()
