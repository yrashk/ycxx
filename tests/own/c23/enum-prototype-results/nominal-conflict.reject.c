typedef enum { valve_idle = -6, valve_running = 2 } ValveState;
typedef enum { motor_idle = -6, motor_running = 2 } MotorState;
extern ValveState read_state(void);
extern MotorState read_state(void);  //! error
