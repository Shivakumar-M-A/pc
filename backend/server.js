const express = require('express');
const cors = require('cors');
const path = require('path');
const filterRoute = require('./routes/filterRoute');

const app = express();
app.use(cors());
app.use(express.json());
app.use('/', express.static(path.join(__dirname, '..', 'frontend')));
app.use('/api/filter', filterRoute);
app.use('/filtered', express.static(path.join(__dirname, '..', 'filtered')));
app.use('/uploads', express.static(path.join(__dirname, '..', 'uploads')));

const PORT = 3000;
app.listen(PORT, () => console.log(`🚀 Server running: http://localhost:${PORT}`));
