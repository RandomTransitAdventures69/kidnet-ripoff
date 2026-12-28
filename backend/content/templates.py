import json
import re
from dataclasses import dataclass
from pathlib import Path
from typing import Any

from ..core.errors import NotFoundError, ValidationError
from ..profiles import GRADE_BANDS


_IDENTIFIER = re.compile(r"^[A-Za-z0-9][A-Za-z0-9_-]*$")
_DIFFICULTIES = {"easy", "medium", "hard"}


@dataclass(frozen=True)
class Question:
    id: str
    prompt: str
    answers: tuple[str, ...]
    correct_answer: str
    explanation: str


@dataclass(frozen=True)
class Lesson:
    id: str
    title: str
    difficulty: str
    questions: tuple[Question, ...]
    metadata: dict[str, Any]


@dataclass(frozen=True)
class LessonTemplate:
    template_id: str
    grade_band: str
    subject: str
    title: str
    lessons: tuple[Lesson, ...]


def _required_string(value: Any, field: str) -> str:
    if not isinstance(value, str) or not value.strip():
        raise ValidationError(f"{field} must be a non-empty string")
    return value.strip()


def validate_template(data: Any) -> LessonTemplate:
    if not isinstance(data, dict):
        raise ValidationError("Template must be a JSON object")
    version = data.get("schema_version")
    if isinstance(version, bool) or not isinstance(version, int) or version != 1:
        raise ValidationError("schema_version must be 1")
    template_id = _required_string(data.get("template_id"), "template_id")
    if not _IDENTIFIER.fullmatch(template_id):
        raise ValidationError("template_id may only contain letters, numbers, underscores, and hyphens")
    grade_band = _required_string(data.get("grade_band"), "grade_band")
    if grade_band not in GRADE_BANDS:
        raise ValidationError(f"Unsupported grade_band: {grade_band}")
    subject = _required_string(data.get("subject"), "subject")
    title = _required_string(data.get("title"), "title")
    raw_lessons = data.get("lessons")
    if not isinstance(raw_lessons, list) or not raw_lessons:
        raise ValidationError("lessons must be a non-empty array")

    lessons = []
    lesson_ids = set()
    for index, raw_lesson in enumerate(raw_lessons):
        prefix = f"lessons[{index}]"
        if not isinstance(raw_lesson, dict):
            raise ValidationError(f"{prefix} must be an object")
        lesson_id = _required_string(raw_lesson.get("id"), f"{prefix}.id")
        if lesson_id in lesson_ids:
            raise ValidationError(f"Duplicate lesson id: {lesson_id}")
        lesson_ids.add(lesson_id)
        lesson_title = _required_string(raw_lesson.get("title"), f"{prefix}.title")
        difficulty = _required_string(raw_lesson.get("difficulty"), f"{prefix}.difficulty").lower()
        if difficulty not in _DIFFICULTIES:
            raise ValidationError(f"{prefix}.difficulty must be easy, medium, or hard")
        metadata = raw_lesson.get("metadata", {})
        if not isinstance(metadata, dict):
            raise ValidationError(f"{prefix}.metadata must be an object")
        raw_questions = raw_lesson.get("questions")
        if not isinstance(raw_questions, list) or not raw_questions:
            raise ValidationError(f"{prefix}.questions must be a non-empty array")

        questions = []
        question_ids = set()
        for question_index, raw_question in enumerate(raw_questions):
            question_prefix = f"{prefix}.questions[{question_index}]"
            if not isinstance(raw_question, dict):
                raise ValidationError(f"{question_prefix} must be an object")
            question_id = _required_string(raw_question.get("id"), f"{question_prefix}.id")
            if question_id in question_ids:
                raise ValidationError(f"Duplicate question id in {lesson_id}: {question_id}")
            question_ids.add(question_id)
            prompt = _required_string(raw_question.get("prompt"), f"{question_prefix}.prompt")
            raw_answers = raw_question.get("answers")
            if (
                not isinstance(raw_answers, list)
                or len(raw_answers) < 2
                or any(not isinstance(answer, str) or not answer.strip() for answer in raw_answers)
            ):
                raise ValidationError(f"{question_prefix}.answers must contain at least two non-empty strings")
            answers = tuple(answer.strip() for answer in raw_answers)
            correct_answer = _required_string(
                raw_question.get("correct_answer"),
                f"{question_prefix}.correct_answer",
            )
            if correct_answer not in answers:
                raise ValidationError(f"{question_prefix}.correct_answer must match one of its answers")
            explanation = _required_string(
                raw_question.get("explanation"),
                f"{question_prefix}.explanation",
            )
            questions.append(Question(question_id, prompt, answers, correct_answer, explanation))
        lessons.append(Lesson(lesson_id, lesson_title, difficulty, tuple(questions), metadata))

    return LessonTemplate(template_id, grade_band, subject, title, tuple(lessons))


class ContentStore:
    def __init__(self, content_dir: str | Path):
        self.content_dir = Path(content_dir)

    def load_template(self, template_id: str) -> LessonTemplate:
        if not isinstance(template_id, str) or not _IDENTIFIER.fullmatch(template_id):
            raise ValidationError("Invalid template id")
        path = self.content_dir / f"{template_id}.json"
        try:
            with path.open(encoding="utf-8") as stream:
                data = json.load(stream)
        except FileNotFoundError as exc:
            raise NotFoundError(f"Content template not found: {template_id}") from exc
        except json.JSONDecodeError as exc:
            raise ValidationError(f"Invalid JSON in {path}: {exc}") from exc
        except OSError as exc:
            raise ValidationError(f"Unable to read content template {path}: {exc}") from exc
        template = validate_template(data)
        if template.template_id != template_id:
            raise ValidationError(
                f"Template id mismatch: requested {template_id}, file declares {template.template_id}"
            )
        return template

