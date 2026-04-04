# Car Theft Detection Application Backend

## Setup Instructions
1. Clone the repository:
   ```bash
   git clone https://github.com/Muhammadumer1997/Car-Theft-Detection-Application-Backend.git
   cd Car-Theft-Detection-Application-Backend
   ```

2. Install the required packages:
   ```bash
   pip install -r requirements.txt
   ```

3. Setup environment variables:
   Create a `.env` file in the root directory and set the following variables:
   - DATABASE_URL: Your database URL
   - SECRET_KEY: Your secret key for token generation
   - OTHER_CONFIG: Any other necessary configuration
   
4. Run the application:
   ```bash
   uvicorn app.main:app --host 0.0.0.0 --port 8000
   ```

## IP Configuration Instructions
- Ensure that your server allows incoming connections on port 8000.
- If you are using a cloud service, configure the firewall settings to allow traffic through port 8000.
- On local machines, you may need to modify your router settings to forward traffic to your local machine if you intend to access it externally."# Car-Theft-Full" 
