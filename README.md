# Car Theft Detection Application Backend

## Introduction
This project is a backend application designed for detecting car theft incidents through various algorithms and techniques. It provides API endpoints to interact with the frontend, handling data and providing real-time analytics.

## Setup Instructions
1. **Clone the Repository**  
   ```bash  
   git clone https://github.com/Muhammadumer1997/Car-Theft-Detection-Application-Backend.git  
   cd Car-Theft-Detection-Application-Backend  
   ```  
2. **Install Dependencies**  
   Ensure you have Node.js installed. Then run:  
   ```bash  
   npm install  
   ```  
3. **Environment Variables**  
   Create a `.env` file in the root directory and add the necessary environment variables.  
4. **Start the Application**  
   ```bash  
   npm start  
   ```  

## API Endpoints
### 1. `POST /api/detect-theft`
- **Description**: Detects car theft based on provided data.  
- **Request Body**:  
   ```json  
   {  
     "vehicleId": "string",  
     "location": {  
       "latitude": "number",  
       "longitude": "number"  
     },  
     "status": "string"  
   }  
   ```  
- **Response**:  
   - **200 OK**: Returns detection result.  
   - **400 Bad Request**: Invalid request data.

### 2. `GET /api/reports`
- **Description**: Retrieves theft reports.
- **Response**:  
   Returns an array of theft reports.  

## Features
- Real-time car theft detection.
- Comprehensive logging and reporting system.
- Support for various vehicle data inputs.

## Usage Examples
1. **Detecting a Theft**  
   ```bash  
   curl -X POST http://localhost:3000/api/detect-theft -H 'Content-Type: application/json' -d '{"vehicleId":"123ABC", "location":{"latitude":34.0522,"longitude":-118.2437}, "status":"stolen"}'  
   ```  
2. **Retrieving Reports**  
   ```bash  
   curl -X GET http://localhost:3000/api/reports  
   ```  

## License
This project is licensed under the MIT License.