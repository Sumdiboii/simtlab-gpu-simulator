mod matrix_validation;
mod reduction_validation;
mod reference;
mod response;
mod simulator;
mod vector_validation;

fn main() -> Result<(), Box<dyn std::error::Error>> {
    let executable = simulator::simulator_executable_path();
    let vectors = vector_validation::validate_vectors(&executable)?;
    let reductions = reduction_validation::validate_reductions(&executable)?;
    let matrices = matrix_validation::validate_matrices(&executable)?;
    let total = vectors + reductions + matrices;
    println!(
        "validated vector: {vectors}, reduction: {reductions}, matrix: {matrices}, total: {total} cases against {}",
        executable.display()
    );
    Ok(())
}
