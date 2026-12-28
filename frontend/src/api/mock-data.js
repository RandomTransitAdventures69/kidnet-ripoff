/**
 * Temporary mock data for frontend development.
 * Keep isolated so it can be removed/replaced when backend is ready.
 * No educational business logic here; just sample UI data.
 */

export const mockProfiles = [
  { id: 'p-ava', name: 'Ava', gradeBand: 'K', gradeLabel: 'Kindergarten' },
  { id: 'p-mateo', name: 'Mateo', gradeBand: '1-5', gradeLabel: 'Grade 3' },
  { id: 'p-jordan', name: 'Jordan', gradeBand: '6-8', gradeLabel: 'Grade 7' },
];

export const mockGradeBands = [
  { id: 'VPK', label: 'VPK' },
  { id: 'Pre-K', label: 'Pre-K' },
  { id: 'Kindergarten', label: 'Kindergarten' },
  { id: '1-5', label: 'Grades 1–5' },
  { id: '6-8', label: 'Grades 6–8' },
];

export const mockSubjects = [
  { id: 'reading', name: 'Reading' },
  { id: 'math', name: 'Math' },
  { id: 'science', name: 'Science' },
  { id: 'social-studies', name: 'Social Studies' },
];

export const mockLessons = [
  {
    id: 'count-to-three', templateId: 'counting', title: 'Count to three', subject: 'Mathematics', gradeBand: 'VPK', difficulty: 'easy', description: 'Practice counting up to three.', estimatedMinutes: 5,
    questions: [
      { id: 'stars-1', prompt: 'How many stars are there?', answers: ['2', '3', '4'], correct_answer: '3', explanation: 'Count each star: one, two, three.' },
    ],
  },
  {
    id: 'letter-a', templateId: 'alphabet', title: 'Letter A', subject: 'Reading', gradeBand: 'Pre-K', difficulty: 'easy', description: 'Learn the letter A and its sound.', estimatedMinutes: 5,
    questions: [
      { id: 'letter-a-1', prompt: 'Which picture starts with the letter A?', answers: ['Apple', 'Ball', 'Cat'], correct_answer: 'Apple', explanation: 'Apple starts with the letter A.' },
      { id: 'letter-a-2', prompt: 'What sound does the letter A make?', answers: ['ah', 'buh', 'cuh'], correct_answer: 'ah', explanation: "The letter A makes the 'ah' sound, like in apple." },
    ],
  },
  {
    id: 'letter-b', templateId: 'alphabet', title: 'Letter B', subject: 'Reading', gradeBand: 'Pre-K', difficulty: 'easy', description: 'Learn the letter B and its sound.', estimatedMinutes: 5,
    questions: [
      { id: 'letter-b-1', prompt: 'Which picture starts with the letter B?', answers: ['Ball', 'Apple', 'Dog'], correct_answer: 'Ball', explanation: 'Ball starts with the letter B.' },
      { id: 'letter-b-2', prompt: 'What sound does the letter B make?', answers: ['buh', 'ah', 'duh'], correct_answer: 'buh', explanation: "The letter B makes the 'buh' sound, like in ball." },
    ],
  },
  {
    id: 'add-one-plus-one', templateId: 'addition', title: '1 + 1', subject: 'Mathematics', gradeBand: 'Kindergarten', difficulty: 'easy', description: 'Practice adding 1 plus 1.', estimatedMinutes: 5,
    questions: [
      { id: 'add-1-1', prompt: 'What is 1 plus 1?', answers: ['1', '2', '3'], correct_answer: '2', explanation: 'One plus one equals two.' },
      { id: 'add-1-1-dots', prompt: 'Count the dots: one dot plus one dot makes how many?', answers: ['1', '2', '3'], correct_answer: '2', explanation: 'One dot and one more dot makes two dots total.' },
    ],
  },
  {
    id: 'add-two-plus-two', templateId: 'addition', title: '2 + 2', subject: 'Mathematics', gradeBand: 'Kindergarten', difficulty: 'easy', description: 'Practice adding 2 plus 2.', estimatedMinutes: 5,
    questions: [
      { id: 'add-2-2', prompt: 'What is 2 plus 2?', answers: ['3', '4', '5'], correct_answer: '4', explanation: 'Two plus two equals four.' },
      { id: 'add-2-2-dots', prompt: 'Count the dots: two dots plus two dots makes how many?', answers: ['3', '4', '5'], correct_answer: '4', explanation: 'Two dots and two more dots makes four dots total.' },
    ],
  },
  {
    id: 'plants-need-sun', templateId: 'plants', title: 'Plants Need Sunlight', subject: 'Science', gradeBand: 'Grade 1', difficulty: 'easy', description: 'Learn what plants need to grow.', estimatedMinutes: 8,
    questions: [
      { id: 'plants-sun-1', prompt: 'What do plants need to grow?', answers: ['Sunlight', 'Rocks', 'Clouds'], correct_answer: 'Sunlight', explanation: 'Plants use sunlight to make their own food.' },
      { id: 'plants-sun-2', prompt: 'Where does a plant get its energy?', answers: ['From the sun', 'From the soil', 'From the air'], correct_answer: 'From the sun', explanation: 'Plants turn sunlight into energy through their leaves.' },
    ],
  },
  {
    id: 'plant-parts', templateId: 'plants', title: 'Parts of a Plant', subject: 'Science', gradeBand: 'Grade 1', difficulty: 'easy', description: 'Learn the parts of a plant.', estimatedMinutes: 8,
    questions: [
      { id: 'plant-parts-1', prompt: 'Which part of the plant grows underground?', answers: ['Roots', 'Leaves', 'Flower'], correct_answer: 'Roots', explanation: 'Roots grow underground and soak up water.' },
      { id: 'plant-parts-2', prompt: 'Which part of the plant catches sunlight?', answers: ['Leaves', 'Roots', 'Stem'], correct_answer: 'Leaves', explanation: 'Leaves spread out to catch sunlight.' },
    ],
  },
  {
    id: 'map-directions', templateId: 'reading-map', title: 'Cardinal Directions', subject: 'Social Studies', gradeBand: 'Grades 6-8', difficulty: 'easy', description: 'Learn cardinal directions on a map.', estimatedMinutes: 10,
    questions: [
      { id: 'map-dir-1', prompt: 'Which direction does a compass needle usually point?', answers: ['North', 'South', 'West'], correct_answer: 'North', explanation: 'A compass needle points toward magnetic north.' },
      { id: 'map-dir-2', prompt: 'If north is up on a map, which direction is down?', answers: ['South', 'East', 'West'], correct_answer: 'South', explanation: 'South is opposite north on most maps.' },
    ],
  },
  {
    id: 'map-scale', templateId: 'reading-map', title: 'Map Scale and Distance', subject: 'Social Studies', gradeBand: 'Grades 6-8', difficulty: 'medium', description: 'Learn how map scale works.', estimatedMinutes: 12,
    questions: [
      { id: 'map-scale-1', prompt: 'What does a map scale tell you?', answers: ['The relationship between map distance and real distance', 'The names of cities', 'The height of mountains'], correct_answer: 'The relationship between map distance and real distance', explanation: 'A map scale shows how map measurements relate to real-world distances.' },
      { id: 'map-scale-2', prompt: 'If one inch on a map equals ten miles, how many miles is three inches?', answers: ['10 miles', '20 miles', '30 miles'], correct_answer: '30 miles', explanation: 'Three inches times ten miles per inch equals thirty miles.' },
    ],
  },
];

export const mockSettings = {
  largeText: false,
  highContrast: false,
  reduceMotion: false,
  offlineMode: true,
};

export const mockParentControls = {
  dailyTimeLimitMinutes: 45,
  allowedGradeBands: ['VPK', 'Pre-K', 'Kindergarten', '1-5', '6-8'],
  requirePinForParentArea: true,
};
