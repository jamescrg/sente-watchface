module.exports = [
  { type: 'heading', defaultValue: 'Timely Modern' },
  {
    type: 'section',
    items: [
      { type: 'heading', defaultValue: 'Weather' },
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
