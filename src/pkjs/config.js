module.exports = [
  { type: 'heading', defaultValue: 'Spare' },
  {
    type: 'section',
    items: [
      { type: 'heading', defaultValue: 'Weather' },
      { type: 'toggle', messageKey: 'SHOW_WEATHER', label: 'Show weather', defaultValue: true },
      {
        type: 'select',
        messageKey: 'UNITS',
        label: 'Temperature units',
        defaultValue: 'fahrenheit',
        options: [
          { label: 'Fahrenheit', value: 'fahrenheit' },
          { label: 'Celsius', value: 'celsius' }
        ]
      }
    ]
  },
  { type: 'submit', defaultValue: 'Save' }
];
