from __future__ import annotations

from datetime import datetime, timezone
from pathlib import Path

from PySide6.QtCore import QPoint, QRect, Qt
from PySide6.QtGui import QColor, QFont, QPainter, QPixmap
from PySide6.QtWidgets import (
    QAbstractButton,
    QButtonGroup,
    QCheckBox,
    QComboBox,
    QDialog,
    QDialogButtonBox,
    QFormLayout,
    QFileDialog,
    QFrame,
    QGridLayout,
    QHBoxLayout,
    QLabel,
    QLineEdit,
    QListWidget,
    QListWidgetItem,
    QMainWindow,
    QMessageBox,
    QPushButton,
    QScrollArea,
    QSizePolicy,
    QSpinBox,
    QStackedWidget,
    QVBoxLayout,
    QWidget,
)

from backend.content.templates import ContentStore, Lesson, LessonTemplate
from backend.core.app import Application
from backend.core.errors import BackendError
from backend.dealerfuckingsucksaswacs import ParentControls
from backend.games import GameRegistry
from backend.profiles import GRADE_BANDS, Profile, ProfileManager
from backend.progress import ProgressTracker
from backend.settings import SettingsStore
from .audio import AudioService


THEME = """
QMainWindow, QWidget#rootSurface {
    background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 #b8f5fb, stop:0.55 #6ad8eb, stop:1 #47b8da);
    color: #292047;
    font-family: "Arial";
}
QFrame#sidebar {
    background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 #7138bd, stop:1 #3d267f);
    border-right: 5px solid #ff8a24;
}
QLabel { color: #292047; }
QLabel#brand { font-size: 29px; font-weight: 900; color: #fff3a5; }
QLabel#subtitle { color: #d7faff; font-size: 13px; font-weight: 800; }
QLabel#muted { color: #554876; }
QLabel#pageTitle { color: #53308e; font-family: "Trebuchet MS"; font-size: 30px; font-weight: 900; }
QLabel#sectionTitle { color: #482b80; font-size: 21px; font-weight: 850; }
QPushButton {
    color: #38245e;
    background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 #fff8ae, stop:0.45 #ffe66c, stop:1 #ffc145);
    border: 3px solid #67449b;
    border-radius: 19px;
    padding: 11px 16px;
    min-height: 42px;
    font-size: 16px;
    font-weight: 800;
}
QPushButton:hover {
    background: qlineargradient(x1:0, y1:0, x2:1, y2:1, stop:0 #d9ff90, stop:1 #66e4d7);
    border-color: #3a8b86;
}
QPushButton:focus {
    background: #fff3a5;
    border: 4px solid #ff6d28;
}
QPushButton:checked { background: #cbff73; border: 3px solid #ff762e; }
QPushButton:pressed { background: #ffad43; border-style: inset; }
QPushButton:disabled { color: #81799a; background: #e6e3ed; }
QPushButton#navButton {
    background: rgba(255,255,255,20);
    color: #fff8dc;
    border: 2px solid rgba(255,255,255,55);
    text-align: left;
    padding: 8px 13px;
    min-height: 45px;
    border-radius: 15px;
}
QPushButton#navButton:checked, QPushButton#navButton:focus {
    background: #ff8a24;
    color: #351961;
    border: 3px solid #fff4aa;
}
QPushButton#primary {
    color: #fffdf2;
    background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 #ff8c35, stop:1 #f45537);
    border-color: #763b91;
}
QFrame#panel {
    background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 #fffde5, stop:1 #fff2bd);
    border: 3px solid #65459a;
    border-radius: 21px;
}
QFrame#homeArt {
    background: #64d5ed;
    border: 5px solid #fff2a1;
    border-radius: 24px;
}
QListWidget, QLineEdit, QComboBox, QSpinBox {
    color: #292047;
    background: #fffef1;
    border: 3px solid #7251a2;
    border-radius: 12px;
    padding: 8px;
    selection-background-color: #43cadd;
}
QListWidget::item { padding: 10px; }
QListWidget::item:selected { color: #38245e; background: #cfff75; border: 2px solid #ff762e; }
QCheckBox { color: #38245e; spacing: 10px; font-weight: 700; }
QCheckBox::indicator { width: 21px; height: 21px; border: 2px solid #67449b; border-radius: 5px; background: #fffef1; }
QCheckBox::indicator:checked { background: #a9ed51; border-color: #4a8d45; }
QScrollArea { border: none; background: transparent; }
"""

LARGE_TEXT_THEME = (
    THEME.replace("font-size: 30px;", "font-size: 36px;")
    .replace("font-size: 21px;", "font-size: 25px;")
    .replace("font-size: 16px;", "font-size: 19px;")
)


def panel(*children: QWidget) -> QFrame:
    frame = QFrame()
    frame.setObjectName("panel")
    layout = QVBoxLayout(frame)
    layout.setContentsMargins(20, 18, 20, 18)
    layout.setSpacing(12)
    for child in children:
        layout.addWidget(child)
    return frame


def page_layout(page: QWidget) -> QVBoxLayout:
    layout = QVBoxLayout(page)
    layout.setContentsMargins(8, 8, 8, 8)
    layout.setSpacing(10)
    return layout


def heading(title: str, subtitle: str = "") -> QWidget:
    wrapper = QWidget()
    layout = QVBoxLayout(wrapper)
    layout.setContentsMargins(0, 0, 0, 0)
    title_label = QLabel(title)
    title_label.setObjectName("pageTitle")
    layout.addWidget(title_label)
    if subtitle:
        desc = QLabel(subtitle)
        desc.setObjectName("muted")
        desc.setWordWrap(True)
        layout.addWidget(desc)
    return wrapper


class KidNetWindow(QMainWindow):
    NAV_ITEMS = (
        ("home", "⌂   Home"),
        ("lessons", "✦   Lessons"),
        ("profiles", "☺   Profiles"),
        ("parents", "♡   Grown-ups"),
        ("games", "▣   Games"),
        ("settings", "⚙   Settings"),
    )

    def __init__(self, application: Application):
        super().__init__()
        self.backend = application
        self.profiles = ProfileManager(application.database)
        self.progress = ProgressTracker(application.database)
        self.settings = SettingsStore(application.config.settings_path, application.database)
        self.parents = ParentControls(application.database)
        self.games = GameRegistry()
        self.content = ContentStore(application.config.resolved_content_dir)
        self.audio = AudioService(self)
        self.active_profile: Profile | None = None
        self.current_route = "home"
        self._showing_quiz = False
        self._templates: tuple[LessonTemplate, ...] | None = None
        self._nav_buttons: dict[str, QPushButton] = {}

        self.setWindowTitle("KidNet")
        self.setMinimumSize(820, 600)
        large_text = bool(self.settings.get_system("large_text", False))
        self.setStyleSheet(LARGE_TEXT_THEME if large_text else THEME)
        self.audio.music.errorOccurred.connect(self._on_audio_error)
        self._qt_application().setFont(QFont("Arial", 18 if large_text else 14))
        self.audio.set_enabled(bool(self.settings.get_system("audio_enabled", False)))
        self._build_shell()
        self._restore_profile()
        self._apply_text_size()
        if not self.profiles.list():
            self._show_onboarding()
        elif self.active_profile is None:
            self.navigate("profiles")
        else:
            self.navigate("home")

    def _build_shell(self) -> None:
        root = QWidget()
        root.setObjectName("rootSurface")
        shell = QHBoxLayout(root)
        shell.setContentsMargins(0, 0, 0, 0)
        shell.setSpacing(0)

        self.sidebar = QFrame()
        self.sidebar.setObjectName("sidebar")
        self.sidebar.setFixedWidth(238)
        side = QVBoxLayout(self.sidebar)
        side.setContentsMargins(20, 28, 16, 20)
        side.setSpacing(12)
        brand = QLabel("KidNet")
        brand.setObjectName("brand")
        tagline = QLabel("LEARN • PLAY • GROW")
        tagline.setObjectName("subtitle")
        side.addWidget(brand)
        side.addWidget(tagline)
        side.addSpacing(20)

        for route, label in self.NAV_ITEMS:
            button = QPushButton(label)
            button.setObjectName("navButton")
            button.setCheckable(True)
            button.setFocusPolicy(Qt.FocusPolicy.StrongFocus)
            button.clicked.connect(lambda checked=False, key=route: self.navigate(key))
            self._nav_buttons[route] = button
            side.addWidget(button)
        side.addStretch(1)
        self.sidebar_hint = QLabel("A little learning world, right at home.")
        self.sidebar_hint.setObjectName("muted")
        self.sidebar_hint.setWordWrap(True)
        side.addWidget(self.sidebar_hint)
        shell.addWidget(self.sidebar)

        content_column = QVBoxLayout()
        content_column.setContentsMargins(22, 16, 22, 16)
        content_column.setSpacing(14)
        header = QHBoxLayout()
        self.profile_indicator = QLabel("Learner: not selected")
        self.profile_indicator.setObjectName("sectionTitle")
        self.status_indicator = QLabel("Offline learning • This device")
        self.status_indicator.setObjectName("muted")
        header.addWidget(self.profile_indicator)
        header.addStretch(1)
        header.addWidget(self.status_indicator)
        content_column.addLayout(header)

        self.stack = QStackedWidget()
        content_column.addWidget(self.stack, 1)
        self.footer = QLabel("KidNet is ready.")
        self.footer.setObjectName("muted")
        content_column.addWidget(self.footer)
        shell.addLayout(content_column, 1)
        self.setCentralWidget(root)

    def _restore_profile(self) -> None:
        profiles = self.profiles.list()
        selected_id = self.settings.get_system("active_profile_id")
        self.active_profile = next((p for p in profiles if p.id == selected_id), None)
        if self.active_profile is None and len(profiles) == 1:
            self.active_profile = profiles[0]
            self._save_active_profile()
        self._sync_profile_label()

    def _sync_profile_label(self) -> None:
        name = self.active_profile.name if self.active_profile else "not selected"
        grade = f" • {self.active_profile.grade_band}" if self.active_profile else ""
        self.profile_indicator.setText(f"Learner: {name}{grade}")

    def _save_active_profile(self) -> None:
        if self.active_profile:
            self.settings.set_system("active_profile_id", self.active_profile.id)
            self._apply_text_size()
        self._sync_profile_label()

    def _apply_text_size(self, profile_override: bool | None = None) -> None:
        large_text = bool(self.settings.get_system("large_text", False))
        if self.active_profile:
            if profile_override is None:
                profile_override = self.settings.get_profile(
                    self.active_profile.id,
                    "large_text",
                    None,
                )
            if profile_override is not None:
                large_text = bool(profile_override)
        application = self._qt_application()
        if application is not None:
            application.setFont(QFont("Arial", 18 if large_text else 14))
        self.setStyleSheet(LARGE_TEXT_THEME if large_text else THEME)

    def _replace_page(self, widget: QWidget, route: str) -> None:
        while self.stack.count():
            old = self.stack.widget(0)
            self.stack.removeWidget(old)
            old.deleteLater()
        self.stack.addWidget(widget)
        self.stack.setCurrentWidget(widget)
        self.current_route = route
        for key, button in self._nav_buttons.items():
            button.setChecked(key == route)

    def navigate(self, route: str) -> None:
        if self.active_profile is None and route != "profiles":
            self._show_onboarding()
            return
        builders = {
            "home": self._home_page,
            "lessons": self._lessons_page,
            "profiles": self._profiles_page,
            "parents": self._parents_page,
            "games": self._games_page,
            "settings": self._settings_page,
        }
        builder = builders.get(route, self._home_page)
        self.sidebar.setVisible(True)
        self._replace_page(builder(), route)
        self._showing_quiz = False

    def _show_onboarding(self) -> None:
        self.sidebar.setVisible(False)
        page = QWidget()
        layout = QVBoxLayout(page)
        layout.setContentsMargins(30, 30, 30, 30)
        layout.addStretch(1)
        layout.addWidget(heading("Welcome to KidNet!", "Let’s make a learner profile to get started."))
        layout.addSpacing(18)

        name = QLineEdit()
        name.setPlaceholderText("Learner name")
        name.setObjectName("oobeName")
        grade = QComboBox()
        grade.setObjectName("oobeGrade")
        grade.addItems(GRADE_BANDS)
        form = QFormLayout()
        form.addRow("Name", name)
        form.addRow("Grade band", grade)
        form_panel = panel()
        form_panel.layout().addLayout(form)
        layout.addWidget(form_panel, 0, Qt.AlignmentFlag.AlignHCenter)
        error = QLabel("")
        error.setStyleSheet("color: #ff9a9a;")
        error.setObjectName("oobeError")
        layout.addWidget(error, 0, Qt.AlignmentFlag.AlignHCenter)
        create = QPushButton("Create learner profile")
        create.setObjectName("primary")
        create.setDefault(True)
        create.clicked.connect(lambda: self._finish_onboarding(name, grade, error))
        layout.addWidget(create, 0, Qt.AlignmentFlag.AlignHCenter)
        layout.addStretch(1)
        self._replace_page(page, "oobe")
        name.setFocus()

    def _finish_onboarding(self, name: QLineEdit, grade: QComboBox, error: QLabel) -> None:
        try:
            self.active_profile = self.profiles.create(name.text(), grade.currentText())
            self._save_active_profile()
            self.navigate("home")
        except BackendError as exc:
            error.setText(str(exc))

    def _home_page(self) -> QWidget:
        page = QWidget()
        layout = page_layout(page)
        label = self.active_profile.name if self.active_profile else "there"
        layout.addWidget(heading(f"Hi, {label}!", "Pick a place to explore. Your learning stays on this device."))
        banner = SkyBanner()
        banner_layout = QVBoxLayout(banner)
        banner_layout.setContentsMargins(22, 16, 22, 16)
        welcome = QLabel("Your learning world")
        welcome.setObjectName("pageTitle")
        subtitle = QLabel("Big discoveries start with one little step.")
        subtitle.setObjectName("muted")
        banner_layout.addStretch(1)
        banner_layout.addWidget(welcome)
        banner_layout.addWidget(subtitle)
        layout.addWidget(banner)
        layout.addSpacing(18)

        destinations = (
            ("📚", "Lessons", "Find something\nnew to learn.", "lessons"),
            ("☺", "Learners", "Choose a learner\nprofile.", "profiles"),
            ("♡", "Grown-ups", "Screen-time\ncontrols.", "parents"),
        )
        tiles = QGridLayout()
        tiles.setContentsMargins(0, 0, 0, 0)
        tiles.setSpacing(10)
        for column, (icon, title, caption, route) in enumerate(destinations):
            tile = QPushButton(f"{icon}\n{title}\n{caption}")
            tile.setObjectName("homeTile")
            tile.setMinimumWidth(0)
            tile.setSizePolicy(QSizePolicy.Policy.Expanding, QSizePolicy.Policy.Expanding)
            tile.setFocusPolicy(Qt.FocusPolicy.StrongFocus)
            tile.clicked.connect(lambda checked=False, page=route: self.navigate(page))
            tiles.addWidget(tile, 0, column)
        for column in range(len(destinations)):
            tiles.setColumnStretch(column, 1)
        tiles.setRowStretch(0, 1)
        layout.addLayout(tiles)
        layout.addStretch(1)

        completed = self.progress.completed_lessons(self.active_profile.id) if self.active_profile else set()
        summary = QLabel(f"Lessons completed: {len(completed)}")
        summary.setObjectName("sectionTitle")
        layout.addWidget(panel(summary))
        self.footer.setText("Offline-first learning • No account or internet required")
        return page

    def _profiles_page(self) -> QWidget:
        page = QWidget()
        layout = page_layout(page)
        layout.addWidget(heading("Learner profiles", "Local profiles keep each learner’s settings and progress separate."))
        listing = QListWidget()
        profiles = self.profiles.list()
        for profile in profiles:
            item = QListWidgetItem(f"{profile.name}   •   {profile.grade_band}")
            item.setData(Qt.ItemDataRole.UserRole, profile.id)
            listing.addItem(item)
            if self.active_profile and profile.id == self.active_profile.id:
                listing.setCurrentItem(item)
        layout.addWidget(listing, 1)

        actions = QGridLayout()
        actions.setHorizontalSpacing(10)
        actions.setVerticalSpacing(10)
        add = QPushButton("Add learner")
        add.clicked.connect(lambda: self._edit_profile())
        edit = QPushButton("Edit selected")
        edit.clicked.connect(lambda: self._edit_selected_profile(listing))
        use = QPushButton("Use selected")
        use.setObjectName("primary")
        use.clicked.connect(lambda: self._select_listed_profile(listing))
        remove = QPushButton("Delete selected")
        remove.clicked.connect(lambda: self._delete_selected_profile(listing))
        for index, button in enumerate((add, edit, use, remove)):
            actions.addWidget(button, index // 2, index % 2)
        layout.addLayout(actions)
        self.footer.setText(f"{len(profiles)} profile(s) stored locally")
        return page

    def _edit_profile(self, existing: Profile | None = None) -> None:
        dialog = QDialog(self)
        dialog.setWindowTitle("Edit learner" if existing else "Add learner")
        form = QFormLayout(dialog)
        name = QLineEdit(existing.name if existing else "")
        grade = QComboBox()
        grade.addItems(GRADE_BANDS)
        if existing:
            grade.setCurrentText(existing.grade_band)
        form.addRow("Name", name)
        form.addRow("Grade band", grade)
        buttons = QDialogButtonBox(
            QDialogButtonBox.StandardButton.Save | QDialogButtonBox.StandardButton.Cancel
        )
        form.addRow(buttons)
        buttons.accepted.connect(dialog.accept)
        buttons.rejected.connect(dialog.reject)
        if dialog.exec() != QDialog.DialogCode.Accepted:
            return
        if not name.text().strip():
            QMessageBox.warning(self, "Name required", "Enter a learner name.")
            return
        if existing:
            self.profiles.update(existing.id, name=name.text(), grade_band=grade.currentText())
        else:
            self.profiles.create(name.text(), grade.currentText())
        self.navigate("profiles")

    def _edit_selected_profile(self, listing: QListWidget) -> None:
        profile = self._profile_from_list(listing)
        if profile:
            self._edit_profile(profile)

    def _select_listed_profile(self, listing: QListWidget) -> None:
        profile = self._profile_from_list(listing)
        if profile:
            self.active_profile = profile
            self._save_active_profile()
            self.navigate("home")

    def _delete_selected_profile(self, listing: QListWidget) -> None:
        profile = self._profile_from_list(listing)
        if not profile:
            return
        answer = QMessageBox.question(
            self,
            "Delete learner?",
            f"Delete {profile.name} and this profile’s saved progress?",
            QMessageBox.StandardButton.Yes | QMessageBox.StandardButton.No,
        )
        if answer != QMessageBox.StandardButton.Yes:
            return
        self.profiles.delete(profile.id)
        if self.active_profile and self.active_profile.id == profile.id:
            self.active_profile = None
            self.settings.set_system("active_profile_id", None)
        if not self.profiles.list():
            self._show_onboarding()
        else:
            self.navigate("profiles")

    def _profile_from_list(self, listing: QListWidget) -> Profile | None:
        item = listing.currentItem()
        if item is None:
            return None
        return self.profiles.get(item.data(Qt.ItemDataRole.UserRole))

    def _load_templates(self) -> tuple[LessonTemplate, ...]:
        if self._templates is None:
            template_ids = sorted(
                path.stem
                for path in self.content.content_dir.glob("*.json")
                if path.stem != "manifest"
            )
            self._templates = tuple(self.content.load_template(template_id) for template_id in template_ids)
        return self._templates

    def _lessons_page(self) -> QWidget:
        page = QWidget()
        layout = page_layout(page)
        layout.addWidget(heading("Lesson library", "Choose a lesson. Completed lessons are marked in your profile."))
        filters = QHBoxLayout()
        grade_filter = QComboBox()
        grade_filter.addItem("All grade bands", "")
        for grade_band in GRADE_BANDS:
            grade_filter.addItem(grade_band, grade_band)
        subject_filter = QComboBox()
        subject_filter.addItem("All subjects", "")
        listing = QListWidget()
        open_button = QPushButton("Open selected lesson")
        open_button.setObjectName("primary")
        open_button.clicked.connect(lambda: self._open_selected_lesson(listing))
        listing.itemActivated.connect(lambda item: self._open_selected_lesson(listing))

        try:
            templates = self._load_templates()
        except BackendError as exc:
            layout.addWidget(heading("Lessons unavailable", str(exc)))
            return page

        subjects = sorted({template.subject for template in templates})
        subject_filter.addItems(subjects)
        filters.addWidget(QLabel("Grade"))
        filters.addWidget(grade_filter)
        filters.addWidget(QLabel("Subject"))
        filters.addWidget(subject_filter)
        filters.addStretch(1)
        layout.addLayout(filters)
        layout.addWidget(listing, 1)
        layout.addWidget(open_button)

        def refill() -> None:
            listing.clear()
            grade = grade_filter.currentData()
            subject = subject_filter.currentText()
            completed = self.progress.completed_lessons(self.active_profile.id) if self.active_profile else set()
            for template in templates:
                if grade and template.grade_band != grade:
                    continue
                if subject and subject != "All subjects" and template.subject != subject:
                    continue
                for lesson in template.lessons:
                    mark = "✓" if lesson.id in completed else "○"
                    item = QListWidgetItem(
                        f"{mark}   {lesson.title}     —     {template.subject} · {template.grade_band} · {lesson.difficulty}"
                    )
                    item.setData(Qt.ItemDataRole.UserRole, (template.template_id, lesson.id))
                    listing.addItem(item)
            if listing.count():
                listing.setCurrentRow(0)

        grade_filter.currentIndexChanged.connect(refill)
        subject_filter.currentIndexChanged.connect(refill)
        refill()
        self.footer.setText(f"{sum(len(t.lessons) for t in templates)} lesson(s) available")
        return page

    def _open_selected_lesson(self, listing: QListWidget) -> None:
        item = listing.currentItem()
        if item is None:
            return
        template_id, lesson_id = item.data(Qt.ItemDataRole.UserRole)
        template = self.content.load_template(template_id)
        lesson = next(lesson for lesson in template.lessons if lesson.id == lesson_id)
        self._replace_page(self._quiz_page(template, lesson), "lessons")
        self._showing_quiz = True

    def _quiz_page(self, template: LessonTemplate, lesson: Lesson) -> QWidget:
        page = QWidget()
        outer = page_layout(page)
        outer.addWidget(heading(lesson.title, f"{template.subject} • {template.grade_band} • {lesson.difficulty}"))
        scroll = QScrollArea()
        scroll.setWidgetResizable(True)
        content = QWidget()
        layout = page_layout(content)
        answer_groups: list[tuple[object, object, QLabel]] = []
        for index, question in enumerate(lesson.questions, start=1):
            question_box = QFrame()
            question_box.setObjectName("panel")
            q_layout = QVBoxLayout(question_box)
            q_layout.setSpacing(10)
            prompt = QLabel(f"{index}. {question.prompt}")
            prompt.setObjectName("sectionTitle")
            prompt.setWordWrap(True)
            q_layout.addWidget(prompt)
            group = QButtonGroup(question_box)
            for answer in question.answers:
                choice = QPushButton(answer)
                choice.setCheckable(True)
                choice.setProperty("answer", answer)
                group.addButton(choice)
                q_layout.addWidget(choice)
            feedback = QLabel("")
            feedback.setWordWrap(True)
            feedback.setObjectName("muted")
            q_layout.addWidget(feedback)
            layout.addWidget(question_box)
            answer_groups.append((question, group, feedback))
        layout.addStretch(1)
        scroll.setWidget(content)
        outer.addWidget(scroll, 1)
        result = QLabel("")
        result.setObjectName("sectionTitle")
        outer.addWidget(result)
        actions = QHBoxLayout()
        submit = QPushButton("Check my answers")
        submit.setObjectName("primary")
        back = QPushButton("Back to lessons")
        back.clicked.connect(lambda: self.navigate("lessons"))
        actions.addWidget(submit)
        actions.addWidget(back)
        outer.addLayout(actions)

        started = datetime.now(timezone.utc)
        if self.active_profile:
            self.parents.record_activity(self.active_profile.id, "lesson_started")

        def check_answers() -> None:
            selected = [group.checkedButton() for _, group, _ in answer_groups]
            if any(button is None for button in selected):
                result.setText("Choose an answer for each question first.")
                return
            correct = 0
            for (question, group, feedback), button in zip(answer_groups, selected):
                answer = button.property("answer")
                is_correct = answer == question.correct_answer
                correct += int(is_correct)
                feedback.setText(
                    ("Correct! " if is_correct else f"Not quite — the answer is {question.correct_answer}. ")
                    + question.explanation
                )
                for choice in group.buttons():
                    choice.setEnabled(False)
            if self.active_profile:
                try:
                    self.progress.record_attempt(
                        self.active_profile.id,
                        lesson.id,
                        correct,
                        len(answer_groups),
                        completed=True,
                    )
                    duration = max(0, int((datetime.now(timezone.utc) - started).total_seconds()))
                    self.parents.record_activity(
                        self.active_profile.id,
                        "lesson_completed",
                        duration_seconds=duration,
                    )
                except BackendError as exc:
                    result.setText(f"Could not save your progress: {exc}")
                    return
            result.setText(f"You got {correct} of {len(answer_groups)} correct. Progress saved!")
            submit.setEnabled(False)

        submit.clicked.connect(check_answers)
        self.footer.setText("Take your time. You can try another lesson anytime.")
        return page

    def _parents_page(self) -> QWidget:
        page = QWidget()
        layout = page_layout(page)
        layout.addWidget(heading("Grown-ups", "Screen-time policy and recent learning activity for this profile."))
        if self.active_profile is None:
            layout.addWidget(QLabel("Choose a learner profile first."))
            return page
        policy = self.parents.get_policy(self.active_profile.id)
        status = self.parents.screen_time_status(self.active_profile.id)
        enabled = QCheckBox("Enforce a daily screen-time limit")
        enabled.setChecked(policy.enabled)
        limit = QSpinBox()
        limit.setRange(0, 1440)
        limit.setSuffix(" minutes")
        limit.setValue(policy.daily_limit_minutes or 45)
        form = QFormLayout()
        form.addRow(enabled)
        form.addRow("Daily limit", limit)
        save = QPushButton("Save screen-time policy")
        save.setObjectName("primary")
        message = QLabel(
            f"Used today: {status.used_seconds // 60} min"
            + (f" • {status.remaining_seconds // 60} min remaining" if status.remaining_seconds is not None else " • no limit")
        )
        save.clicked.connect(
            lambda: self._save_parent_policy(enabled.isChecked(), limit.value(), message)
        )
        activity_list = QListWidget()
        for event in self.parents.list_activity(self.active_profile.id, limit=20):
            activity_list.addItem(
                f"{event.occurred_at}   •   {event.event_type.replace('_', ' ')}   •   {event.duration_seconds}s"
            )
        layout.addWidget(panel(message))
        policy_panel = panel()
        policy_panel.layout().addLayout(form)
        policy_panel.layout().addWidget(save)
        layout.addWidget(policy_panel)
        layout.addWidget(QLabel("Recent activity"))
        layout.addWidget(activity_list, 1)
        return page

    def _save_parent_policy(self, enabled: bool, minutes: int, message: QLabel) -> None:
        if self.active_profile is None:
            return
        policy = self.parents.set_policy(
            self.active_profile.id,
            enabled=enabled,
            daily_limit_minutes=minutes if enabled else None,
        )
        message.setText(
            f"Policy saved • {'limit ' + str(policy.daily_limit_minutes) + ' minutes/day' if policy.enabled else 'no limit'}"
        )

    def _settings_page(self) -> QWidget:
        page = QWidget()
        layout = page_layout(page)
        layout.addWidget(heading("Settings", "Preferences are stored locally on this device."))
        audio = QCheckBox("Enable local audio")
        audio.setChecked(bool(self.settings.get_system("audio_enabled", False)))
        large_text = QCheckBox("Use larger text")
        large_text.setChecked(bool(self.settings.get_system("large_text", False)))
        learner_large_text = QCheckBox("Use larger text for this learner")
        learner_large_text.setChecked(
            bool(
                self.settings.get_profile(
                    self.active_profile.id,
                    "large_text",
                    self.settings.get_system("large_text", False),
                )
            )
        )
        reduced_motion = QCheckBox("Reduce motion")
        reduced_motion.setChecked(bool(self.settings.get_system("reduce_motion", False)))
        save = QPushButton("Save preferences")
        save.setObjectName("primary")
        notice = QLabel("")
        save.clicked.connect(
            lambda: self._save_settings(
                audio,
                large_text,
                learner_large_text,
                reduced_motion,
                notice,
            )
        )
        music_path = QLineEdit(str(self.settings.get_system("music_file", "")))
        self._music_path = music_path
        music_path.setPlaceholderText("Choose a local audio file")
        choose_music = QPushButton("Choose music file")
        choose_music.clicked.connect(lambda: self._choose_music_file(music_path))
        play_music = QPushButton("Play")
        play_music.clicked.connect(lambda: self._play_music(music_path, notice))
        stop_music = QPushButton("Stop")
        stop_music.clicked.connect(self.audio.stop_music)
        music_row = QHBoxLayout()
        music_row.addWidget(music_path, 1)
        music_row.addWidget(choose_music)
        music_row.addWidget(play_music)
        music_row.addWidget(stop_music)
        options = panel(audio, large_text, learner_large_text, reduced_motion)
        options.layout().addWidget(QLabel("Optional local music (not bundled)"))
        options.layout().addLayout(music_row)
        options.layout().addWidget(save)
        options.layout().addWidget(notice)
        layout.addWidget(options)
        layout.addWidget(heading("About KidNet", "Native Qt Widgets • Offline-first • Local SQLite data"))
        layout.addStretch(1)
        return page

    def _save_settings(
        self,
        audio: QCheckBox,
        large_text: QCheckBox,
        learner_large_text: QCheckBox,
        reduced_motion: QCheckBox,
        notice: QLabel,
    ) -> None:
        try:
            self.settings.set_system("audio_enabled", audio.isChecked())
            self.settings.set_system("large_text", large_text.isChecked())
            self.settings.set_system("reduce_motion", reduced_motion.isChecked())
            self.settings.set_system("music_file", self._music_path.text())
            if self.active_profile:
                self.settings.set_profile(
                    self.active_profile.id,
                    "large_text",
                    learner_large_text.isChecked(),
                )
            self.audio.set_enabled(audio.isChecked())
            self._apply_text_size(learner_large_text.isChecked())
            notice.setText("Preferences saved.")
        except BackendError as exc:
            notice.setText(f"Could not save preferences: {exc}")

    @staticmethod
    def _qt_application():
        from PySide6.QtWidgets import QApplication

        return QApplication.instance()

    def _choose_music_file(self, field: QLineEdit) -> None:
        filename, _ = QFileDialog.getOpenFileName(
            self,
            "Choose local music",
            field.text(),
            "Audio files (*.wav *.mp3 *.ogg *.flac *.m4a);;All files (*)",
        )
        if filename:
            field.setText(filename)
            self.settings.set_system("music_file", filename)
            self._music_path = field

    def _play_music(self, field: QLineEdit, notice: QLabel) -> None:
        if not self.settings.get_system("audio_enabled", False):
            notice.setText("Enable local music and sound effects, then save preferences to play audio.")
            return
        try:
            self.audio.set_enabled(True)
            self.audio.play_music(field.text())
        except (OSError, ValueError) as exc:
            notice.setText(str(exc))

    def _on_audio_error(self, _error, message: str) -> None:
        self.status_indicator.setText(f"Audio playback error: {message}")

    def keyPressEvent(self, event) -> None:
        key_directions = {
            Qt.Key.Key_Left: (-1, 0),
            Qt.Key.Key_Right: (1, 0),
            Qt.Key.Key_Up: (0, -1),
            Qt.Key.Key_Down: (0, 1),
        }
        if event.key() in (Qt.Key.Key_Escape, Qt.Key.Key_Back):
            if self._showing_quiz:
                self.navigate("lessons")
            elif self.current_route != "home":
                self.navigate("home")
            else:
                super().keyPressEvent(event)
            return
        direction = key_directions.get(event.key())
        focus = self.focusWidget()
        if direction and isinstance(focus, QAbstractButton):
            if self._move_button_focus(focus, direction):
                event.accept()
                return
        super().keyPressEvent(event)

    def _move_button_focus(self, current: QAbstractButton, direction: tuple[int, int]) -> bool:
        origin = current.mapTo(self, QPoint(current.width() // 2, current.height() // 2))
        dx, dy = direction
        candidates: list[tuple[float, QAbstractButton]] = []
        for candidate in self.findChildren(QAbstractButton):
            if candidate is current or not candidate.isVisible() or not candidate.isEnabled():
                continue
            if candidate.focusPolicy() == Qt.FocusPolicy.NoFocus:
                continue
            point = candidate.mapTo(self, QPoint(candidate.width() // 2, candidate.height() // 2))
            offset_x, offset_y = point.x() - origin.x(), point.y() - origin.y()
            primary = offset_x * dx + offset_y * dy
            if primary <= 0:
                continue
            cross_axis = abs(offset_x * dy - offset_y * dx)
            candidates.append((primary + cross_axis * 2.5, candidate))
        if not candidates:
            return False
        _, target = min(candidates, key=lambda candidate: candidate[0])
        target.setFocus(Qt.FocusReason.TabFocusReason)
        return True

    def _games_page(self) -> QWidget:
        page = QWidget()
        layout = page_layout(page)
        layout.addWidget(heading("Games", "Game entries appear here when a game is registered."))
        games = self.games.list()
        if not games:
            layout.addWidget(panel(QLabel("No games are registered yet. The game registry is ready for future modules.")))
        for game in games:
            layout.addWidget(panel(QLabel(game.name), QLabel(game.description)))
        layout.addStretch(1)
        return page


class SkyBanner(QFrame):
    def __init__(self):
        super().__init__()
        self.setObjectName("homeArt")
        self.setMinimumHeight(165)
        self.setMaximumHeight(210)
        asset = Path(__file__).resolve().parents[1] / "frontend" / "assets" / "kidnet-cd-world.svg"
        self.pixmap = QPixmap(str(asset))

    def paintEvent(self, event) -> None:
        painter = QPainter(self)
        try:
            if self.pixmap.isNull():
                painter.fillRect(self.rect(), QColor("#173b62"))
            else:
                scaled = self.pixmap.scaled(
                    self.size(),
                    Qt.AspectRatioMode.KeepAspectRatioByExpanding,
                    Qt.TransformationMode.SmoothTransformation,
                )
                x = max(0, (scaled.width() - self.width()) // 2)
                y = max(0, (scaled.height() - self.height()) // 2)
                source = QRect(x, y, self.width(), self.height())
                painter.drawPixmap(self.rect(), scaled, source)
            painter.fillRect(self.rect(), QColor(38, 27, 91, 24))
        finally:
            painter.end()
