import { pageHeader, el, notice, clear } from '../components/ui.js';
import { getLesson } from '../api/client.js';

export async function render(container, { params }) {
  const lessonId = params.get('id');
  const page = el('div', { className: 'page' },
    pageHeader({
      kicker: 'Lesson',
      title: 'Lesson',
      lead: 'Read each question and choose your answer.',
    }),
  );
  const body = el('div');
  page.appendChild(body);
  container.appendChild(page);

  if (!lessonId) {
    clear(body);
    body.appendChild(notice({
      tone: 'warn',
      title: 'No lesson selected',
      message: 'Go back to Lessons and choose a lesson to open.',
    }));
    body.appendChild(el('div', { style: 'margin-top: 16px;' },
      el('a', { className: 'btn btn-secondary', href: '#/lessons', text: 'Back to lessons' })
    ));
    return;
  }

  body.appendChild(notice({ tone: 'info', title: 'Loading lesson', message: 'Please wait a moment.' }));

  try {
    const result = await getLesson(lessonId);
    const lesson = result.data;
    clear(body);

    if (!lesson) {
      body.appendChild(notice({ tone: 'warn', title: 'Lesson not found', message: 'This lesson could not be found. It may not be available on this device yet.' }));
      body.appendChild(el('div', { style: 'margin-top: 16px;' }, el('a', { className: 'btn btn-secondary', href: '#/lessons', text: 'Back to lessons' })));
      return;
    }

    const titleEl = page.querySelector('.page-title');
    if (titleEl) titleEl.textContent = lesson.title || 'Lesson';

    if (result.source === 'mock') {
      body.appendChild(el('div', { style: 'margin-bottom: 16px;' },
        notice({ tone: 'warn', title: 'Sample lesson', message: 'This is sample lesson content for UI preview. Real lesson content comes from the local backend.' })
      ));
    }

    const card = el('article', { className: 'card' },
      el('p', { className: 'page-kicker', text: formatSubject(lesson.subject) }),
      el('h2', { className: 'card-title', style: 'font-size: 1.4rem;', text: lesson.title || 'Lesson' }),
      el('p', { className: 'card-meta', text: `Grade level: ${lesson.gradeBand || 'All grades'}` }),
    );

    const questions = lesson.questions || [];
    const selections = {};
    let submitted = false;

    const form = el('form', { style: 'margin-top: 16px;' });

    for (const question of questions) {
      const questionBox = el('div', { className: 'question-card', style: 'margin-bottom: 20px;' },
        el('p', { className: 'question-prompt', text: question.prompt }),
      );

      const optionsList = el('div', { className: 'answer-options' });
      for (const answer of question.answers) {
        const radioId = `ans-${question.id}-${answer.replace(/\s+/g, '-')}`;
        const option = el('label', { className: 'answer-option', style: 'display:block; margin:6px 0; cursor:pointer;' },
          el('input', {
            type: 'radio',
            name: `q-${question.id}`,
            value: answer,
            id: radioId,
            onChange: () => { selections[question.id] = answer; },
          }),
          el('span', { style: 'margin-left: 8px;', text: answer }),
        );
        optionsList.appendChild(option);
      }
      questionBox.appendChild(optionsList);
      form.appendChild(questionBox);
    }

    const submitBtn = el('button', {
      className: 'btn btn-primary',
      type: 'button',
      text: 'Submit answers',
      style: 'margin-top: 12px;',
      onClick: () => handleSubmit(),
    });

    const resultsBox = el('div', { style: 'margin-top: 20px;' });
    const backBtn = el('a', {
      className: 'btn btn-secondary',
      href: '#/lessons',
      text: 'Back to lessons',
      style: 'margin-top: 16px; display:inline-block;',
    });

    function handleSubmit() {
      let correctCount = 0;
      clear(resultsBox);

      for (const question of questions) {
        const selected = selections[question.id];
        const isCorrect = selected === question.correct_answer;

        if (isCorrect) correctCount++;

        const feedback = el('div', { className: `feedback ${isCorrect ? 'correct' : 'incorrect'}`, style: 'margin-top: 10px; padding: 10px; border-radius: 6px;' },
          el('p', { className: 'feedback-title', text: isCorrect ? 'Correct!' : 'Not quite.' }),
          el('p', { className: 'feedback-explanation', text: question.explanation }),
        );

        // Find the question box and append feedback after options
        const questionBox = form.querySelector(`[name="q-${question.id}"]`).closest('.question-card');
        questionBox.appendChild(feedback);

        // Disable all radios for this question
        const radios = form.querySelectorAll(`input[name="q-${question.id}"]`);
        for (const radio of radios) {
          radio.disabled = true;
        }
      }

      submitBtn.disabled = true;
      submitBtn.textContent = 'Submitted';

      const scoreMsg = el('p', { className: 'score-summary', style: 'margin-top: 16px; font-weight: 600;' },
        `You got ${correctCount} of ${questions.length} correct.`
      );
      resultsBox.appendChild(scoreMsg);
      resultsBox.appendChild(backBtn);
      body.appendChild(resultsBox);
    }

    card.appendChild(form);
    card.appendChild(submitBtn);
    card.appendChild(resultsBox);
    body.appendChild(card);

  } catch (err) {
    clear(body);
    body.appendChild(notice({
      tone: 'error',
      title: 'Could not load this lesson',
      message: 'Please check the connection and try again.',
    }));
    body.appendChild(el('div', { style: 'margin-top: 16px;' }, el('a', { className: 'btn btn-secondary', href: '#/lessons', text: 'Back to lessons' })));
  }
}

function formatSubject(subject) {
  if (!subject) return 'Lesson';
  return String(subject).replace(/-/g, ' ').replace(/\b\w/g, (c) => c.toUpperCase());
}
