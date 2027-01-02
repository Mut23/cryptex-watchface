var ROW_OPTIONS = [
  { label: 'Weekday and day (FR27)', value: '1' },
  { label: 'Date (11 27)', value: '2' },
  { label: 'Year (2026)', value: '7' },
  { label: 'Battery and temperature (8541)', value: '8' },
  { label: 'Temperature (0041)', value: '3' },
  { label: 'Battery (0085)', value: '5' },
  { label: 'Steps (8214)', value: '4' },
  { label: 'Random digits', value: '0' },
  { label: 'Blank', value: '6' }
];

var HOUR_OPTIONS = [];
for (var h = 0; h < 24; h++) {
  var hh = h < 10 ? '0' + h : '' + h;
  HOUR_OPTIONS.push({ label: hh + ':00', value: '' + h });
}

module.exports = [
  { type: 'heading', defaultValue: 'Cryptex' },
  {
    type: 'section',
    items: [
      { type: 'heading', defaultValue: 'Rows' },
      { type: 'text', defaultValue: 'The middle row is always the time, and the half-hidden top and bottom rows are random digits. Choose what the rows either side of the time show. Battery digits are yellow, or orange at 30% and below.' },
      { type: 'select', messageKey: 'ROW_2', label: 'Above the time', defaultValue: '1', options: ROW_OPTIONS },
      { type: 'select', messageKey: 'ROW_4', label: 'Below the time', defaultValue: '8', options: ROW_OPTIONS }
    ]
  },
  {
    type: 'section',
    items: [
      { type: 'heading', defaultValue: 'Look' },
      {
        type: 'select',
        messageKey: 'STYLE',
        label: 'Time highlight',
        defaultValue: '0',
        options: [
          { label: 'None', value: '0' },
          { label: 'Solid bar', value: '1' },
          { label: 'Outline', value: '2' }
        ]
      },
      { type: 'color', messageKey: 'ACCENT', label: 'Highlight colour', defaultValue: 'FF0000', sunlight: true, capabilities: ['COLOR'] },
      {
        type: 'select',
        messageKey: 'BACKDROP',
        label: 'Background style',
        defaultValue: '1',
        options: [
          { label: 'Plain black (original)', value: '0' },
          { label: 'Industrial plate', value: '1' },
          { label: 'Dark obsidian', value: '2' }
        ],
        description: 'The face behind the digits. Industrial plate is the brushed metal chassis with closed column lines, a left rail and matching 4 x 4 sprocket holes punched through both edges, spaced by the hole size and track width. Dark obsidian is charcoal-grey frosted glass (a fine dither, not pure black) with quiet dark-grey column lines, with no rails, holes, seams or rivets. Pick Plain black for the original face. Etched-in digits only apply to the industrial plate.'
      },
      {
        type: 'toggle',
        messageKey: 'ETCHED',
        label: 'Etched-in digits',
        description: 'Instead of flat printed digits, each numeral is cut into the metal plate: a black wall 1 px up-left, a light-grey lit lip 1 px down-right, and the inlay at its true position. White, yellow/orange battery and time-row accent colours all stay in their original colour, with no tooling marks inside the groove. Only applies with the Industrial plate background.',
        defaultValue: true
      },
      {
        type: 'select',
        messageKey: 'FX3D_MODE',
        label: '3D surface effect',
        defaultValue: '0',
        options: [
          { label: 'Off (flat)', value: '0' },
          { label: 'Cylinder', value: '1' },
          { label: 'Inverted cylinder', value: '2' },
          { label: 'Banner', value: '3' }
        ],
        description: 'Bends the finished face into a curved surface using a Rotomotion-style shader: the top and bottom edges compress and the columns bow outwards or inwards, so the digits look wrapped around a drum. Off by default; the middle rows stay flat and readable.'
      },
      {
        type: 'toggle',
        messageKey: 'FX3D_SHADOW',
        label: '3D edge shading',
        description: 'Darkens the outer edges of the curved surface, like light falling off a cylinder. Only applies while a 3D effect is on.',
        defaultValue: true
      },
      { type: 'toggle', messageKey: 'ANIMATE', label: 'Spin columns when they change', defaultValue: true },
      {
        type: 'toggle',
        messageKey: 'SFX_ENABLED',
        label: 'Mechanical sound when spinning',
        description: 'A clean mechanical tick-tock while the rings turn and one crisp click when they lock (no background hiss). Needs a watch with a speaker (Time 2 / Pebble 2 Duo). Switch it off to be completely silent.',
        defaultValue: true
      },
      {
        type: 'select',
        messageKey: 'SFX_MODE',
        label: 'When to play the sound',
        defaultValue: '0',
        options: [
          { label: 'Every spin (every minute)', value: '0' },
          { label: 'On the hour only', value: '1' },
          { label: 'On the hour, only during these hours', value: '2' }
        ],
        description: 'Hourly options play only on the spin that rolls the hour over; the minute spins in between stay silent.'
      },
      {
        type: 'select',
        messageKey: 'SFX_START_HOUR',
        label: 'From (hour)',
        defaultValue: '9',
        options: HOUR_OPTIONS
      },
      {
        type: 'select',
        messageKey: 'SFX_END_HOUR',
        label: 'To (hour, inclusive)',
        defaultValue: '18',
        options: HOUR_OPTIONS,
        description: 'Only the hourly spin inside this range makes a sound (e.g. 09 to 18 means once at each hour from 09:00 to 18:00). A range that runs past midnight (e.g. 22 to 06) is allowed.'
      },
      {
        type: 'slider',
        messageKey: 'SFX_VOLUME',
        label: 'Sound volume',
        defaultValue: 20,
        min: 5,
        max: 100,
        step: 5
      }
    ]
  },
  {
    type: 'section',
    items: [
      { type: 'heading', defaultValue: 'Details' },
      {
        type: 'select',
        messageKey: 'DAY_FIRST',
        label: 'Date order',
        defaultValue: '0',
        options: [
          { label: 'Month, day', value: '0' },
          { label: 'Day, month', value: '1' }
        ]
      },
      {
        type: 'select',
        messageKey: 'UNITS',
        label: 'Temperature units',
        defaultValue: 'fahrenheit',
        options: [
          { label: 'Fahrenheit', value: 'fahrenheit' },
          { label: 'Celsius', value: 'celsius' }
        ]
      },
      { type: 'toggle', messageKey: 'BT_ALERT', label: 'Warn when the phone disconnects', description: 'Buzzes and shows NOBT above the time.', defaultValue: true }
    ]
  },
  { type: 'submit', defaultValue: 'Save' }
];
