/**
 * @typedef {Object} Profile
 * @property {string} id
 * @property {string} name
 * @property {string} gradeBand - e.g. "VPK" | "Pre-K" | "Kindergarten" | "1-5" | "6-8"
 * @property {string} [avatar]
 */

/**
 * @typedef {Object} GradeBand
 * @property {string} id
 * @property {string} label
 */

/**
 * @typedef {Object} Subject
 * @property {string} id
 * @property {string} name
 */

/**
 * @typedef {Object} LessonSummary
 * @property {string} id
 * @property {string} title
 * @property {string} subject
 * @property {string} gradeBand
 * @property {string} [description]
 */

/**
 * @typedef {Object} Settings
 * @property {boolean} [highContrast]
 * @property {boolean} [largeText]
 * @property {boolean} [reduceMotion]
 * @property {boolean} [offlineMode]
 */

export {};
